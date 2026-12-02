import assert from 'node:assert/strict';
import Stripe from 'stripe';

export const STRIPE_API_VERSION = '2026-11-18.endive';

// Server/CLI only. Never copy this module into dist/.
export function stripeFromEnvironment({live = false, env = process.env} = {}) {
  const key = env.STRIPE_SECRET_KEY;
  const mode = live ? 'live' : 'test';
  assert(typeof key === 'string' && new RegExp(`^(rk|rkcs|sk)_${mode}_[A-Za-z0-9]+$`).test(key),
    `Set STRIPE_SECRET_KEY to a ${mode}-mode restricted key in a private environment.`);
  return new Stripe(key, {apiVersion:STRIPE_API_VERSION, timeout:15000, maxNetworkRetries:2,
    appInfo:{name:'Enormous Brain Lil Bot', version:'0.2.0', url:'https://enormousbrain.com/lil-bot/'}});
}

export async function readCheckout(stripe, id) {
  assert(/^plink_[a-zA-Z0-9]+$/.test(id), 'A Payment Link ID is required.');
  const [link,items] = await Promise.all([
    stripe.paymentLinks.retrieve(id,{expand:['shipping_options.shipping_rate']}),
    stripe.paymentLinks.listLineItems(id,{limit:100,expand:['data.price.product']})
  ]);
  return {link,items};
}

export async function lockCheckoutQuantity(stripe, link, items, editionId) {
  assert.equal(link.metadata?.edition, editionId, 'Do not modify another edition.');
  assert.equal(items.has_more, false);
  assert.equal(items.data.length, 1, 'Only a single-item link can be locked.');
  const item = items.data[0];
  assert.equal(item.quantity, 1, 'Review an existing multi-unit link manually.');
  assert(/^li_[a-zA-Z0-9]+$/.test(item.id));
  const updated = await stripe.paymentLinks.update(link.id, {
    line_items:[{id:item.id,quantity:1,adjustable_quantity:{enabled:false}}]
  });
  assert.equal(updated.id, link.id);
  return {paymentLinkId:link.id,lineItemId:item.id,quantity:1,adjustable:false};
}

export async function taxReadiness(stripe) {
  const [settings,registrations] = await Promise.all([
    stripe.tax.settings.retrieve(),
    stripe.tax.registrations.list({status:'active',limit:100})
  ]);
  return {live:settings.livemode, status:settings.status,
    missingFields:settings.status_details?.pending?.missing_fields || [],
    presetTaxCode:settings.defaults?.tax_code || null,
    activeRegistrations:registrations.data.map(r=>({country:r.country,state:r.country_options?.us?.state || null})),
    hasMoreRegistrations:registrations.has_more};
}

export function safeStripeError(error) {
  // SDK errors may carry request context. Never serialize the error object.
  if (error.type?.startsWith('Stripe')) return `Stripe request failed (${error.type}, HTTP ${error.statusCode || 'unknown'}). Check account mode and restricted-key permissions.`;
  return error.message;
}
