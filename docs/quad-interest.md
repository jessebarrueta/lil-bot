# QUAD interest list

The amp family page offers **Express interest** for QUAD availability updates.
The page explicitly says Jesse is gauging demand, there is no guaranteed plan
to build or sell any amps, and enough interest could change that. Signing up
does not place an order, reserve an amp, or take a payment.

## Storage and configuration

`POST /api/quad-interest` saves one record per normalized email in a **private**
Vercel Blob store under `quad-interest/`. The enormousbrain.com route uses
`/lil-bot/api/quad-interest`. There is no public subscriber-list API. Records
include the normalized email, product/source, timestamp, consent flag and
consent-copy version. The form requests consent only for QUAD availability
email; it does not enroll someone in unrelated marketing. No email is sent
automatically by signup or export.

The server needs private Blob credentials and `QUAD_INTEREST_HASH_SECRET`.
That secret must be at least 32 bytes. Keep it stable and securely backed up:
it produces the HMAC filename used to deduplicate addresses. Rotating it
without migrating existing record names would allow duplicate entries.
Neither the Blob token nor the hash secret belongs in browser code, git,
screenshots or logs.

## Retrieve the list

On an authorized machine, install the pinned dependencies with `npm ci` and
provide the store's `BLOB_READ_WRITE_TOKEN` securely in the environment. From
the repository root:

```sh
node scripts/export-quad-interest.mjs --output "$HOME/Downloads/quad-interest.json"
```

The output path is required. The command refuses an existing output unless
you explicitly add `--overwrite`. It reads the private store in pages, fetches
one record at a time, and publishes a complete JSON array with file permissions
`0600`. Each entry contains `email`, `consent`, `consentVersion`, and `createdAt`.
Only the exported count is printed; addresses and credentials are never
printed. A failed read does not replace an earlier export.

Keep exports outside the repository and public website directories. They
contain subscriber addresses and should not be committed or shared publicly.
The export reads the live list rather than pausing new signups, so rerun it
when preparing an availability announcement. This utility does not send one.

## Verification and test cleanup

Use a unique address on a reserved example domain for an end-to-end smoke
test. Confirm that signup persists, repeating it does not create another
record, and an unauthenticated request cannot read the private blob. Then
delete **only that test record** through authenticated Blob administration.
Its pathname is `quad-interest/` followed by the SHA-256 HMAC of the trimmed,
lowercased test email using `QUAD_INTEREST_HASH_SECRET`, followed by `.json`.
Do not delete the prefix or genuine subscribers while cleaning up a test.
Remove any local test exports as well.
