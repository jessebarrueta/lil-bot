// Reads Stripe using a server-side environment variable; never ships a key to dist/.
// Supply an existing Payment Link ID in commerce/settings.json, then run this
// before switching state to "open". No payments or messages are created.
import {readFile,writeFile} from 'node:fs/promises';
import {offerFor,verifyPaymentLink} from '../commerce/offer.mjs';
const root = new URL('../',import.meta.url);
const settingsPath = new URL('commerce/settings.json',root);
const settings = JSON.parse(await readFile(settingsPath,'utf8'));
const materials = JSON.parse(await readFile(new URL('commerce/materials.json',root),'utf8'));
const offer = offerFor(materials,{...settings,state:'requests'});
if (offer.estimated || !offer.editionLimit || !offer.dispatchEstimate) throw new Error('Confirm costs, edition size and dispatch timing first.');
if (!/^plink_[a-zA-Z0-9]+$/.test(settings.paymentLinkId || '')) throw new Error('Set a Payment Link ID in commerce/settings.json.');
const key = process.env.STRIPE_SECRET_KEY;
if (!key || !/^(sk|rk)_live_/.test(key)) throw new Error('Set STRIPE_SECRET_KEY to a live secret or restricted read key in the environment.');
async function readStripe(path) {
  const response = await fetch('https://api.stripe.com/v1/'+path,{headers:{Authorization:`Bearer ${key}`},signal:AbortSignal.timeout(15000)});
  if (!response.ok) throw new Error(`Stripe verification failed (HTTP ${response.status}); check account access and the Payment Link ID.`);
  return response.json();
}
const id = encodeURIComponent(settings.paymentLinkId);
const [link,items] = await Promise.all([
  readStripe(`payment_links/${id}?expand[]=shipping_options.shipping_rate`),
  readStripe(`payment_links/${id}/line_items?limit=100`)
]);
settings.stripeVerification = verifyPaymentLink(link,items,offer);
settings.paymentLinkUrl = link.url;
// Validate public URL and all launch conditions without opening orders implicitly.
offerFor(materials,{...settings,state:'open'});
await writeFile(settingsPath,JSON.stringify(settings,null,2)+'\n');
console.log('Verified live checkout: correct price, $15 U.S. shipping, one bot, bounded run, Card and Link. Order state unchanged.');
