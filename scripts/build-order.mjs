import {readFile,writeFile} from 'node:fs/promises';
import {offerFor,money} from '../commerce/offer.mjs';
const root = new URL('../', import.meta.url);
const read = async path => JSON.parse(await readFile(new URL(path, root), 'utf8'));
const offer = offerFor(await read('commerce/materials.json'), await read('commerce/settings.json'));
const escape = value => String(value).replace(/[&<>"']/g, c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
const dispatchNote = offer.dispatchEstimate ? `${offer.dispatchEstimate} ` : '';
const emailBody = `Hi Jesse,\n\nI'd like a hand-built Lil Bot from the Radio / 01 first edition.\n\nI'm in the U.S.\nName:\nState:\n\nI understand the current target is ${money(offer.priceCents)} plus ${money(offer.shippingCents)} U.S. shipping before applicable tax. ${dispatchNote}The final price, run size and my individual ship date will be confirmed before payment. This is an order request, not a paid order or a reserved serial number.\n\nThanks!`;
const mailto = `mailto:${offer.contactEmail}?subject=${encodeURIComponent('Lil Bot — Radio / 01 order request')}&body=${encodeURIComponent(emailBody)}`;
let action = `<a class="order-action" id="request-order" href="${escape(mailto)}">Request a Lil Bot</a><p class="action-hint">Opens an email to Jesse. No payment or reservation yet.</p><p class="email-fallback" id="email-fallback" role="status" hidden>Send the draft in your email app to complete your request. If it didn’t open, email <a href="mailto:${escape(offer.contactEmail)}">${escape(offer.contactEmail)}</a> with your name and U.S. state. Nothing has been submitted on this page.</p>`;
if (offer.state === 'open') action = `<a class="order-action" href="${escape(offer.paymentLinkUrl)}" rel="noopener">Order a Lil Bot · ${money(offer.priceCents)}</a><p class="action-hint">Secure checkout with Stripe · Card &amp; Link<br>One bot per checkout. U.S. addresses only.</p>`;
if (offer.state === 'closed') action = '<div class="closed-action">Orders are closed for this release</div>';
const values = {
  EDITION:offer.editionLimit ? `Edition of ${offer.editionLimit}` : 'Final edition size to be announced',
  PRICE:money(offer.priceCents), PRICE_LABEL:offer.estimated ? 'estimated price' : 'per bot', SHIPPING:money(offer.shippingCents), TOTAL:money(offer.totalCents),
  ESTIMATE_SUFFIX:offer.estimated ? ' · estimated' : '', MATERIALS:money(offer.materialsCents), CONTACT:offer.contactEmail,
  DISPATCH:offer.dispatchEstimate || 'Build dates will be announced after the physical prototype is finished and tested. Jesse will confirm timing and the final price before taking payment.',
  STATUS_TITLE:offer.state === 'open' ? 'Made in a small, numbered run.' : offer.state === 'closed' ? 'This release is closed.' : 'The first run is taking shape.',
  STATUS_BODY:offer.state === 'open' ? `Edition of ${offer.editionLimit}. ${offer.dispatchEstimate} Each bot receives its own number during assembly.` : offer.state === 'closed' ? 'Thanks for the interest in this little machine. There are no paid orders available through this page.' : 'I’m considering up to 50 bots, with the final run size still to be determined. Physical fit and walking tests come first. Request one and we can talk details before any payment.'
};
let html = await readFile(new URL('commerce/order.template.html',root),'utf8');
html = html.replace(/\{\{([A-Z_]+)\}\}/g, (_, key) => key === 'ACTION' ? action : escape(values[key] ?? (()=>{throw new Error('Unknown template key '+key)})()));
await writeFile(new URL('dist/order/index.html',root),html);
console.log(`Order page: ${offer.state}; materials ${money(offer.materialsCents)}; bot ${money(offer.priceCents)}; shipping ${money(offer.shippingCents)}; edition ${offer.editionLimit ?? 'TBD'}.`);
