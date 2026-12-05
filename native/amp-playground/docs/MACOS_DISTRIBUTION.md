# macOS signing, notarization, and installation

The published alpha.4 is a development build. It is not Developer ID signed or
notarized. A downloaded-install report on 2026-12-05 exposed a second issue:
the AU bundles did not have a complete bundle resource seal. The first strict
CI check also rejected a VST3 seal after JUCE's manifest-generation step. The
build now seals both development formats after resource generation, and all Mac packages must pass strict
signature checks before and after ZIP extraction. These integrity checks do
not make an ad-hoc development signature trusted by Gatekeeper.

Public releases from alpha.5 onward require Developer ID signing, an accepted Apple
notarization submission, stapled tickets, and successful archive verification.
Ordinary CI can still produce clearly identified development artifacts without
signing credentials. Those artifacts cannot pass the public-release gate.

## One-time setup for the project owner

Use the Apple Developer Program team authorized for Enormous Brain's distribution.
No Apple account password, certificate, private key, or app-specific password
should be sent in chat or committed to the repository.

### 1. Export the Developer ID Application identity

If Apple's certificate page disables **Developer ID Application** and says the
**Account Holder** is required, stop at that permission boundary. Create a CSR
on your own Mac using **Keychain Access → Certificate Assistant → Request a
Certificate from a Certificate Authority**, choose **Saved to disk**, and leave
CA Email Address blank. The Account Holder can upload that CSR to issue the
Developer ID Application certificate and return the resulting `.cer` file.
Import it on the same Mac; its matching private key remains in your keychain.
Share the CSR for this step, not a private key or P12 file. Apple's
[CSR instructions](https://developer.apple.com/help/account/certificates/create-a-certificate-signing-request)
and [Developer ID permissions](https://developer.apple.com/help/account/certificates/create-developer-id-certificates)
describe this process.

Use an existing **Developer ID Application** certificate with its private key,
or create one in the Apple Developer account. This is different from an
Apple Development, Mac Distribution, or Developer ID Installer certificate.

On the Mac that holds the private key, open **Keychain Access → My Certificates**,
select the Developer ID Application identity, and choose **File → Export Items**.
Export exactly one signing identity as a password-protected `.p12` file. If P12
export is unavailable, the private key may be missing from that Mac's keychain.
The workflow selects the single valid Developer ID Application identity from
the imported keychain; no signing-identity name needs to be stored separately.

For a file exported as `Amp-Developer-ID.p12` in Downloads, copy its Base64
representation directly to the clipboard on that Mac:

```sh
base64 -i "$HOME/Downloads/Amp-Developer-ID.p12" | pbcopy
```

Paste that into the certificate secret below. Base64 is an encoding, not
encryption; treat it as private signing material.

### 2. Create notarization credentials

Find the selected team's **Team ID** in the Apple Developer account.
Create a dedicated **app-specific password** in the Apple Account's Sign-In
and Security settings for this GitHub notarization workflow. Use that password,
not the normal Apple Account password.

### 3. Add five repository Actions secrets

Open [lil-bot Actions secrets](https://github.com/jessebarrueta/lil-bot/settings/secrets/actions)
and add:

| Secret | Value |
| --- | --- |
| `AMP_MACOS_CERTIFICATE_P12_BASE64` | The Base64-encoded P12 containing the certificate and its private key |
| `AMP_MACOS_CERTIFICATE_PASSWORD` | The password chosen when exporting that P12 |
| `AMP_APPLE_ID` | The Apple Account email authorized to notarize for the selected team |
| `AMP_APPLE_TEAM_ID` | The selected team's Team ID |
| `AMP_APPLE_APP_PASSWORD` | The dedicated Apple app-specific password |

Then open [Actions variables](https://github.com/jessebarrueta/lil-bot/settings/variables/actions)
and set the repository variable **`AMP_MACOS_SIGNING_ENABLED`** to **`true`**.
The distinction matters: the five private values are secrets; the enable flag
is a variable. If signing is enabled and any secret is absent, CI fails with
the missing secret's name and never falls back to an unsigned public package.

## What the workflow does

Only trusted pushes or manual runs of `feat/amp-native-plugin` in this repository
can receive the credentials. Pull-request builds and other branches cannot.

The Mac job imports the P12 into a temporary keychain on its disposable runner,
stores a notarization profile in that same keychain, and invokes:

```sh
bash native/amp-playground/scripts/sign-notarize-macos.sh build/amp
python3 native/amp-playground/scripts/package.py build/amp \
  --platform macOS --output-dir packages --require-notarized
```

The signing script signs all four known Live/Studio AU and VST3 bundles with
Developer ID Application, hardened runtime, and a secure timestamp. It verifies
all architectures, submits those bundles to Apple, requires an **Accepted**
result, staples the ticket to each bundle, and validates each ticket. It never
uses ad-hoc signing as a substitute for a failed Developer ID operation.

Packaging preserves Mac metadata with `ditto`, extracts the final archive, and
checks its signatures, tickets, and module hashes again. CI then installs the
extracted package and loads both actual Audio Unit Cocoa views in mono and
stereo, checking that the editor draws and survives its initialization lifecycle.
The test writes images to the Mac test-log artifact. This is an ordinary native
host test; it does not reproduce Logic's sandbox or the user's Gatekeeper UI.

Credentials are removed from the runner after use. Notarization reports and
editor screenshots are retained with validation logs. The public-release job
requires the verified signing metadata as well as all existing build, audio,
preset, and platform gates. Published release tags/assets remain immutable.

## Local signing alternative

The signing script can also use a Developer ID identity already in a local
keychain and a notarytool keychain profile:

```sh
export AMP_MACOS_SIGN_IDENTITY='Developer ID Application: Your Name (TEAMID)'
export AMP_MACOS_NOTARY_PROFILE='amp-playground'
bash scripts/sign-notarize-macos.sh build-macos
python3 scripts/package.py build-macos --platform macOS --require-notarized
```

Set `AMP_MACOS_KEYCHAIN` if both signing identity and notary profile reside in a
non-default keychain. Instead of a profile, the script supports a compatible
App Store Connect team API key via `AMP_MACOS_NOTARY_KEY_PATH`,
`AMP_MACOS_NOTARY_KEY_ID`, and `AMP_MACOS_NOTARY_ISSUER_ID`. Do not set both
authentication methods together.

## Logic and macOS troubleshooting

Three observations should be kept separate:

| Observation | Meaning and next check |
| --- | --- |
| “Apple could not verify…” / Move to Trash | macOS has not established trust for this downloaded build. Dismissing the dialog is not approval. Prefer the signed/notarized release when available. For a trusted development build, Apple's Privacy & Security UI may offer an item-specific Open Anyway action. |
| “Lower Security Settings” in Logic | The current AU is not declared sandbox-safe. Its optional camera companion uses a localhost listener. Approving this changes the host's sandbox permissions; it is separate from signing/notarization. |
| A blank plug-in window | Does not identify a cause on its own. Check authorization, installed bundle integrity, Plug-in Manager validation, and actual editor loading. Approval of the sandbox prompt does not prove the editor loaded. |

After resolving authorization, select only **Amp Playground Live** and
**Amp Playground Studio** in **Logic Pro → Settings → Plug-in Manager →
Enormous Brain**, then choose **Reset & Rescan Selection**. Reinsert the plug-in
on a test track. Record the validation output and macOS/Logic versions if the
editor remains blank. A full system-wide plug-in cache reset is not the first
troubleshooting step.

The updated installer supports a read-only report:

```sh
bash install-macos.sh --diagnose
```

This command reports installed bundle integrity, signature type, and quarantine
presence, then prints the commands for AU validation. It does not change security policy, remove
quarantine attributes, re-sign installed software, reset caches, or upload logs.
The installer refuses incomplete or corrupt source bundles before replacing
any installed copy, and keeps dated backups of existing versions.

## Official references

- [Apple: Developer ID certificates](https://developer.apple.com/help/account/certificates/create-developer-id-certificates)
- [Apple: Exporting keychain items](https://support.apple.com/guide/keychain-access/import-and-export-keychain-items-kyca35961/mac)
- [Apple: Customizing notarization](https://developer.apple.com/documentation/security/customizing-the-notarization-workflow)
- [GitHub: Installing an Apple certificate on macOS runners](https://docs.github.com/en/actions/how-tos/deploy/deploy-to-third-party-platforms/sign-xcode-applications)
- [Apple: Audio Components and the Application Sandbox](https://developer.apple.com/library/archive/technotes/tn2247/_index.html)
- [Apple: Mac verification alerts](https://support.apple.com/102445)
- [Apple: Rescanning Audio Units in Logic](https://support.apple.com/122179)
