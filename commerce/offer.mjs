import assert from 'node:assert/strict';

export const money = cents => new Intl.NumberFormat('en-US', {style:'currency', currency:'USD', maximumFractionDigits:cents % 100 ? 2 : 0}).format(cents / 100);
export function offerFor(materials, settings) {
  assert.equal(materials.currency, 'usd');
  assert(['estimate','confirmed'].includes(materials.status));
  assert(materials.items.length > 0);
  let materialsCents = 0;
  for (const item of materials.items) {
    assert(Number.isSafeInteger(item.quantity) && item.quantity > 0);
    assert(Number.isSafeInteger(item.unitCents) && item.unitCents >= 0);
    materialsCents += item.quantity * item.unitCents;
  }
  assert(materialsCents > 0 && Number.isSafeInteger(materialsCents));
  assert.equal(settings.multiplier, 2.5);
  assert(Number.isSafeInteger(settings.roundUpCents) && settings.roundUpCents > 0);
  assert.equal(settings.shippingCents, 1500);
  assert.deepEqual(settings.shippingCountries, ['US']);
  assert(['requests','open','closed'].includes(settings.state));
  assert.equal(settings.plannedMaximum, 50);
  assert(settings.editionLimit === null || (Number.isInteger(settings.editionLimit) && settings.editionLimit > 0 && settings.editionLimit <= settings.plannedMaximum));
  const priceCents = Math.ceil(materialsCents * settings.multiplier / settings.roundUpCents) * settings.roundUpCents;
  const offer = {...settings, materialsCents, priceCents, totalCents:priceCents + settings.shippingCents, estimated:materials.status !== 'confirmed', currency:'usd'};
  if (settings.state === 'open') {
    assert(!offer.estimated, 'Confirm material costs before opening paid orders.');
    assert(settings.editionLimit, 'Choose the actual edition size before opening paid orders.');
    assert(settings.dispatchEstimate?.trim(), 'Set a dispatch estimate before opening paid orders.');
    assert(/^plink_[a-zA-Z0-9]+$/.test(settings.paymentLinkId || ''), 'A verified Stripe Payment Link is required.');
    const url = new URL(settings.paymentLinkUrl);
    assert.equal(url.origin, 'https://buy.stripe.com');
    assert(/^\/[a-zA-Z0-9]+$/.test(url.pathname) && !url.search && !url.hash, 'Use a live Stripe Payment Link, not a test link.');
    const v = settings.stripeVerification;
    assert(v && v.live === true && v.paymentLinkId === settings.paymentLinkId && v.priceCents === priceCents && v.shippingCents === 1500 && v.editionLimit === settings.editionLimit && v.url === settings.paymentLinkUrl, 'Verify the exact live checkout before publishing.');
  }
  return offer;
}

export function paymentLinkParameters(offer, priceId, shippingRateId) {
  assert(offer.editionLimit > 0 && offer.editionLimit <= offer.plannedMaximum, 'Choose a run size before creating checkout.');
  assert(offer.dispatchEstimate?.trim(), 'A dispatch estimate is required.');
  assert(!offer.estimated, 'A confirmed BOM is required.');
  return {
    'line_items[0][price]': priceId,
    'line_items[0][quantity]': '1',
    'line_items[0][adjustable_quantity][enabled]': 'false',
    'shipping_address_collection[allowed_countries][0]': 'US',
    'shipping_options[0][shipping_rate]': shippingRateId,
    'restrictions[completed_sessions][limit]': String(offer.editionLimit),
    'payment_method_types[0]': 'card',
    'payment_method_types[1]': 'link',
    'billing_address_collection': 'required',
    'automatic_tax[enabled]': 'true',
    'metadata[edition]': offer.editionId,
    'inactive_message': 'This Lil Bot release is closed. Visit enormousbrain.com/lil-bot/order/ for updates.',
    'custom_text[submit][message]': `Hand-built, individually numbered Lil Bot. ${offer.dispatchEstimate} U.S. shipping only. Your serial number is assigned during assembly.`,
    'after_completion[type]': 'hosted_confirmation',
    'after_completion[hosted_confirmation][custom_message]': 'Thank you for giving a little robot a home. Jesse will follow up about your build and its individual number. Keep your Stripe receipt as your order reference.'
  };
}

export function verifyPaymentLink(link, items, offer, {live = true} = {}) {
  assert.equal(link.livemode, live, 'Stripe mode mismatch.');
  assert.equal(link.active, true, 'The payment link is closed.');
  assert.equal(link.metadata?.edition, offer.editionId);
  assert.deepEqual(link.shipping_address_collection?.allowed_countries, ['US']);
  assert.equal(link.restrictions?.completed_sessions?.limit, offer.editionLimit);
  assert.equal(items.has_more, false);
  assert.equal(items.data.length, 1);
  const item = items.data[0];
  assert.equal(item.quantity, 1);
  assert.notEqual(item.adjustable_quantity?.enabled, true);
  assert.equal(item.price?.unit_amount, offer.priceCents);
  assert.equal(item.price?.currency, 'usd');
  assert.equal(item.price?.type, 'one_time');
  assert.equal(link.shipping_options?.length, 1);
  const rate = link.shipping_options[0].shipping_rate;
  assert.equal(rate.type, 'fixed_amount');
  assert.equal(rate.fixed_amount?.amount, 1500);
  assert.equal(rate.fixed_amount?.currency, 'usd');
  assert.equal(link.automatic_tax?.enabled, true);
  assert.equal(link.allow_promotion_codes, false);
  assert(!link.optional_items?.length, 'Optional items could change the run quantity.');
  assert(link.payment_method_types?.includes('card') && link.payment_method_types?.includes('link'));
  return {live:link.livemode, paymentLinkId:link.id, url:link.url, priceCents:offer.priceCents, shippingCents:1500, editionLimit:offer.editionLimit, verifiedAt:new Date().toISOString()};
}
