// Read-only by default. --lock-quantity explicitly disables buyer quantity edits
// on the configured link. Never changes price, run limit or active state.
import assert from 'node:assert/strict';
import {readFile,writeFile} from 'node:fs/promises';
import {offerFor,verifyPaymentLink} from '../commerce/offer.mjs';
import {stripeFromEnvironment,readCheckout,lockCheckoutQuantity,taxReadiness,safeStripeError} from '../commerce/stripe.mjs';

try {
  const args = process.argv.slice(2);
  assert(args.every(arg=>arg === '--lock-quantity'), 'Only --lock-quantity is supported.');
  const root = new URL('../',import.meta.url);
  const settingsPath = new URL('commerce/settings.json',root);
  const settings = JSON.parse(await readFile(settingsPath,'utf8'));
  const materials = JSON.parse(await readFile(new URL('commerce/materials.json',root),'utf8'));
  const offer = offerFor(materials,{...settings,state:'requests'});
  assert(!offer.estimated && offer.editionLimit && offer.dispatchEstimate, 'Confirm costs, edition size and dispatch timing first.');
  const stripe = stripeFromEnvironment({live:true});
  let {link,items} = await readCheckout(stripe,settings.paymentLinkId);
  let quantityLock;
  if (args.includes('--lock-quantity')) {
    quantityLock = await lockCheckoutQuantity(stripe,link,items,offer.editionId);
    ({link,items} = await readCheckout(stripe,settings.paymentLinkId));
  }
  const verification = verifyPaymentLink(link,items,offer,{quantityLock});
  const tax = await taxReadiness(stripe);
  assert.equal(tax.live,true);
  assert.equal(tax.status,'active', 'Complete Stripe Tax settings before launch.');
  assert(tax.activeRegistrations.length, 'No active registrations recorded. Confirm tax collection requirements before launch.');
  assert(items.data[0].price.product?.tax_code, 'Set a confirmed hardware tax code on the Product.');
  settings.stripeVerification = verification;
  settings.paymentLinkUrl = link.url;
  offerFor(materials,{...settings,state:'open'});
  await writeFile(settingsPath,JSON.stringify(settings,null,2)+'\n');
  console.log('Verified live checkout configuration: price, quantity lock, $15 U.S. shipping, run cap and tax settings. Public order state unchanged. Complete tax-calculation and webhook-delivery tests before launch.');
} catch (error) {
  console.error(safeStripeError(error));
  process.exitCode = 1;
}
