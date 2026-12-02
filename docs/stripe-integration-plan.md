# Enormous Brain — Stripe integration plan

Prepared December 2, 2026 for [enormousbrain.com](https://enormousbrain.com),
“Engineering soft and hard.” Stripe's ChatGPT app is connected to **Enormous Brain
sandbox**. Its `stripe_implementation_planner` returned and accepted a plan for
fixed-price Payment Links and Dashboard Invoicing. Tax and fulfillment details
below supplement the planner with Stripe's official documentation.

## Product decisions

| Need | Implementation | Reason |
| --- | --- | --- |
| Lil Bot payments | One Stripe-hosted Payment Link for the edition | Small product catalog, static website, no custom card collection |
| Link and wallets | Dynamic payment methods, managed in Stripe | Enable Link without hardcoding a payment-method allowlist |
| Engineering invoices | Dashboard draft, human review, Hosted Invoice Page | Suitable for a few individually quoted projects; no automatic customer charge |
| Tax | Stripe Tax on checkout and relevant invoices | Use actual registrations, correct product classifications and customer addresses |
| Numbering | Assign a unique LB serial during assembly | Email interest and opening checkout do not reserve a serial |

The robot price uses 2.5× all material costs, rounded up to $5. The current **budget**
is $70, giving an **estimated $175 price plus $15 U.S. shipping**, before applicable
tax. Confirm the landed BOM and measured print usage before selling. The final
edition cap remains undecided, at most 50 under the current plan. Shipping starts
in **mid-January 2027**; each customer's individual ship date is confirmed before payment.

## What exists now

- Public simulator: https://enormousbrain.com/lil-bot/
- Public order-request page: https://enormousbrain.com/lil-bot/order/
- A homepage project feature links to both.
- `commerce/offer.mjs` produces SDK-compatible Payment Link parameters and checks
  price, quantity, edition cap, U.S. shipping, dynamic methods and tax behavior.
- `commerce/stripe.mjs` uses Stripe Node SDK 23.2.0 and API 2026-11-18.endive.
  Keys are read only from a private environment; no SDK or key ships in `dist/`.
- `npm run stripe:check` reads sandbox Tax settings and registrations.
  `npm run stripe:check -- --live` explicitly targets a live key.
- `npm run checkout:verify` checks the configured live link without opening orders.
  `--lock-quantity` explicitly disables quantity editing on that existing link.

The connected sandbox currently has **no Products or Payment Links**. Stripe Tax
is **pending**, with `head_office` missing and no registrations. Its preset tax code
is for electronically supplied services; do not inherit that blindly for a physical
robot. No checkout, tax calculation, invoice or real payment has been created in
this connected account. These findings apply only to that sandbox. The main
Dashboard account is separate and already has a business location and physical-goods
preset configured. Connect the intended account before reading or changing its
settings; do not overwrite its configuration based on another sandbox's defaults.

## Payments setup

1. Confirm the physical build, final costs, edition size and dispatch timing. Keep
   `state: requests` until paid checkout and fulfillment are ready.
2. Confirm the robot's product tax code and record it in `productTaxCode`.
   Create a dedicated Product and a one-time USD Price. Use explicit `exclusive`
   tax behavior: applicable tax is added to the advertised price.
3. Create one fixed $15 USD Shipping Rate, also with exclusive tax behavior.
4. Create one link using `paymentLinkParameters`. Quantity is one, adjustable
   quantity disabled, only U.S. shipping addresses accepted, no promotions or
   optional items, and completed-session limit equal to the confirmed run size.
5. Enable Link in the account's payment-method settings. Keep dynamic methods;
   test both immediate and delayed payment outcomes before launch. Review
   Adaptive Pricing in the Dashboard if strict USD-only settlement/display is
   required; U.S.-only shipping is independent of payment-method eligibility.
6. Configure branding, support contact, merchant-approved returns/cancellations,
   and an accurate fulfillment estimate. Use Stripe's hosted confirmation.
7. Run the sandbox acceptance checks below, then create and verify the matching
   live configuration. Store only public IDs and verification metadata in Git.

Use the same Payment Link for the whole run. A Payment Link remains reusable
until deactivated or its configured limit is reached; do not create fresh capped
links per visitor. Separate links or robot invoices would bypass the shared cap.
Pause the link in Stripe before closing the public page. A cached page must never
be the authority for stock or payment status.

## Invoicing

Use [Dashboard Invoicing](https://docs.stripe.com/invoicing/dashboard) for separately
quoted work. Start with a draft, the agreed scope, customer billing address,
appropriate service Product/tax code, agreed amount and due date. Review it before
sending the Hosted Invoice Page. Record any project reference in metadata and put
customer-facing scope in the line description. No recipient, amount or invoice
terms have been provided yet, so no invoice has been created or sent.

For the normal robot checkout, enable Stripe email receipts. Post-payment paid
invoices are a separate feature and have an extra fee; they are disabled in the
current parameters. If needed later, enable `invoice_creation` on the same robot
link rather than creating a second collectible invoice for an already-paid order.
Do not sell the limited edition through independent invoices unless its capacity
is explicitly deducted from the single shared run.

## Tax setup and verification

Enter the real business/head-office address in [Stripe Tax settings](https://dashboard.stripe.com/settings/tax).
Confirm existing state registrations before recording them in Stripe. Do not infer
registrations for all states from a general business registration. Recording a
registration is not registering with a tax authority. Collection, registration
and filing are separate tasks; determine obligations with the merchant's tax
advisor, then configure the chosen workflow.

Stripe's catalog search returned **Consumer Electronics (`txcd_34020027`)** and
**General — Tangible Goods (`txcd_99999999`)** as candidates worth reviewing for
Lil Bot. These are candidates, not a selected classification. Consult the
[canonical tax-code guide](https://docs.stripe.com/tax/tax-codes) and confirm the
appropriate code. Engineering services need their own classification; do not
assume the physical robot's code applies to all Enormous Brain sales.

After settings become active and confirmed registrations are recorded, run a
sandbox Tax Calculation with the actual product code and a valid customer address
in a registered jurisdiction. Inspect `taxability_reason`, not just a nonzero
amount. `not_collecting` requires investigation. Test shipping tax as well.
A jurisdiction without an active registration can return zero tax even with
`automatic_tax` enabled. Live settings and registrations must be verified
separately; test settings do not activate live tax collection. Use an invoice
preview for live verification rather than paid live Tax Calculation calls.

## Payment events and fulfillment

Signed webhooks and durable event processing are a remaining launch requirement.
The static site currently has no payment-event backend. Before paid launch:

- Verify signatures with Stripe's SDK against the **raw request body** and a
  private signing secret. Reject invalid signatures and wrong account/mode.
- Handle `checkout.session.completed` and `checkout.session.async_payment_succeeded`;
  retrieve the Session and proceed only when `payment_status` is `paid`.
  Handle `checkout.session.async_payment_failed` without assigning a build.
- Verify the expected edition/link, price, one-unit quantity and U.S. shipping.
  Use Session ID as the unique order key and event ID for deduplication. Save
  durably before returning success; retry storage failures. Duplicate or
  out-of-order events must not create another order or reset fulfillment status.
- Keep customer information private. Store only needed order identifiers/status
  locally and retrieve addresses from Stripe when fulfilling. Do not log payloads
  containing customer details, and never put the fulfillment ledger in Git.
- Jesse assigns serials during assembly and records shipping/tracking. Refunds,
  disputes and cancellations require reconciliation; never recycle a shipped serial.

An order-request email and a visit to a success URL are not evidence of payment.

## Sandbox acceptance and launch

Test: successful payment, decline, authentication challenge, cancellation,
non-U.S. address rejection, fixed quantity, exactly $15 shipping before tax,
correct tax behavior, run-limit closure (including two attempts at the last slot),
refunds, valid/invalid signatures, duplicate events, delayed success/failure,
out-of-order delivery, and persistence failure/retry. Confirm invoice draft/review
and hosted payment behavior with test customers only. No real customers should
receive test invoices.

The code's unit checks are complete; hosted checkout, tax calculations and webhook
delivery are **not yet tested**, because the account/tax inputs and fulfillment
backend are not ready. The public site stays in request mode. After successful
sandbox testing, activate the merchant's live account, use narrowly scoped live
restricted keys, verify the one live link, then publish paid ordering.

For CLI checks, provide `STRIPE_SECRET_KEY` through a private environment. Prefer a
restricted key with read access to Payment Links, Prices, Products, Shipping Rates,
Tax Settings and Tax Registrations. Quantity locking additionally needs Payment
Links write access. Use a separate provisioning key if creating catalog objects.
Keep live/test keys separate. A future Vercel endpoint should use sensitive server
environment variables; no `NEXT_PUBLIC_`/`VITE_` secret and no key pasted in chat.

## Review against the initial scaffold

Fixed: hardcoded payment methods; missing-vs-disabled quantity confusion;
unpinned direct API requests; unchecked tax behavior and product classification;
unclear distinction between receipts and Invoicing. Quantity verification now fails
closed if Stripe omits the setting, unless the same check explicitly locked the
matching line item. SDK errors are reduced to safe diagnostics.

Pending: actual product/price/link creation, tax input/registration confirmation,
end-to-end payment tests, durable signed-webhook processing, and live activation.

Sources: [Payment Links](https://docs.stripe.com/payment-links),
[customization and limits](https://docs.stripe.com/payment-links/customize),
[Tax with Payment Links](https://docs.stripe.com/tax/payment-links),
[Invoicing](https://docs.stripe.com/invoicing/dashboard),
[fulfillment](https://docs.stripe.com/checkout/fulfillment),
[restricted keys](https://docs.stripe.com/keys#manage-your-api-keys),
[post-payment invoice pricing](https://support.stripe.com/questions/pricing-for-post-payment-invoices-for-one-time-purchases-via-checkout-and-payment-links).
