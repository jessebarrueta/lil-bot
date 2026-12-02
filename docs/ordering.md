# Hand-built Lil Bot orders

The public page is `/lil-bot/order/`. The studio header, build area and portfolio
feature link to it. Current state: **order requests by email, no money collected**.
The email button opens a draft; only sending that draft delivers a request.
No email addresses or orders are stored in the browser or public repository.

## Pricing

`commerce/materials.json` is a planning budget, not a validated production BOM.
It totals **$70** including filament/waste, screws, electronics, power allowance,
wiring, packaging and allocated incoming freight. The price is calculated as
`ceil(materials × 2.5 / $5) × $5`: currently **$175 + $15 U.S. shipping = $190**,
before applicable tax. Labor is covered by the multiplier, not included twice.
Replace estimates with actual landed costs and measured print usage after the first build.
Battery/charging parts are not yet selected; the allowance is not a wiring specification.

`commerce/settings.json` keeps the actual edition limit unset. Fifty is a planning
ceiling, not a public assertion that 50 units exist. No fabricated stock counter,
countdown, reservation, serial allocation or promised ship date is shown.

## Stripe / Link activation

Use one Stripe Payment Link for the entire release. Stripe hosts payment details,
addresses, receipts and the payment history. Link is a checkout payment method.
The site does not need a secret key or its own payment database.

1. Confirm the production BOM, set `materials.status` to `confirmed`, choose an
   `editionLimit` of 1–50, and set an accurate `dispatchEstimate` in settings.
2. In Stripe, create the one-time USD Lil Bot price from `offerFor` (not an editable
   buyer-supplied amount). Set quantity to exactly one and disable adjustable quantity.
3. Collect shipping addresses and allow only `US`. Add one fixed **$15 USD** rate.
   Enable Card and Link, disable promotions and optional upsells, and set the
   payment limit to the confirmed edition size. Never use several capped links
   for one run: each link has its own independent limit.
4. Configure the merchant's tax registrations, support and return information in
   Stripe; this integration expects automatic tax enabled. The displayed price
   explicitly excludes applicable tax. Do not invent registrations or policies.
5. Set `metadata.edition=radio-01` on the link. `paymentLinkParameters` in
   `commerce/offer.mjs` produces the corresponding API fields, including a
   truthful hosted thank-you and a custom closed-run message. Use Stripe's hosted
   completion screen; visiting a local success URL is never proof of payment.
6. Set `paymentLinkId` in settings. Run `npm run checkout:verify` with a live Stripe
   secret or restricted read key supplied through the environment. This reads
   back price, quantity, U.S. address restriction, $15 rate, run limit, and mode.
   It writes public IDs and verification metadata only. Never commit a key.
7. After verifying a real test-mode checkout separately, set `state` to `open`,
   run `npm run build:order` and `npm run test:orders`, then deploy. The build
   rejects estimated costs, missing limits/timing, test URLs and mismatched
   verification. Verify again whenever checkout settings or prices change.

Stripe closes its Payment Link after the configured number of completed sessions.
Set page state to `closed` and rebuild when closing the release; Stripe remains
the authority even if someone opens an older cached page. To pause paid orders,
deactivate the link in Stripe first, then update the site.

## Numbering and fulfillment

Each actual completed bot gets a unique serial such as `LB-001`. The website's
sample label is decorative and explicitly marked as an example. It does not
reserve number 001. Assign numbers during assembly using Stripe's paid orders
as the source of truth. Keep a private fulfillment ledger with Stripe session ID,
serial, assembly status and tracking. Do not put customer information in Git.
Check paid status in Stripe before building or shipping; email requests are not
paid orders. Do not recycle shipped serials or silently increase the edition size.

## Checks

`npm run build:order` renders the static page from the shared pricing config.
`npm run test:orders` covers cost math, missing launch details, shipping/quantity
restrictions, mismatched checkout data and the truthful request-only state.

Sources: [Payment Links](https://docs.stripe.com/payment-links),
[limits and address collection](https://docs.stripe.com/payment-links/customize),
[Link](https://support.stripe.com/questions/adding-link-to-your-site).
