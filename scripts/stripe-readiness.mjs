// Read-only account check. Defaults to a sandbox; --live requires a live key.
import assert from 'node:assert/strict';
import {stripeFromEnvironment,taxReadiness,safeStripeError} from '../commerce/stripe.mjs';
try {
  const args = process.argv.slice(2);
  assert(args.every(arg=>arg === '--live'), 'Only --live is supported.');
  const live = args.includes('--live');
  const report = await taxReadiness(stripeFromEnvironment({live}));
  assert.equal(report.live,live,'Stripe account mode mismatch.');
  console.log(JSON.stringify(report,null,2));
  if (report.status !== 'active' || !report.activeRegistrations.length) {
    console.log('Tax collection is not verified. Complete missing settings and confirm registration requirements. No settings were changed.');
    process.exitCode = 1;
  }
} catch (error) {
  console.error(safeStripeError(error));
  process.exitCode = 1;
}
