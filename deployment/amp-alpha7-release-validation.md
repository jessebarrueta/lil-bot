# Amp Playground alpha.7 — published release validation

Verified on December 5, 2026 (America/Los_Angeles).

- [Public alpha / pre-release](https://github.com/jessebarrueta/lil-bot/releases/tag/amp-playground-v0.1.0-alpha.7), release ID `470926765`.
- [Exact source](https://github.com/jessebarrueta/lil-bot/tree/79e2a48ebc8e59f68d0edcd961571063dba305a2/native/amp-playground): `79e2a48ebc8e59f68d0edcd961571063dba305a2`.
- [Successful build and publication run](https://github.com/jessebarrueta/lil-bot/actions/runs/47612092053): `47612092053`.

The release is public, marked pre-release, and its tag resolves to that exact
commit. All three build jobs and the publication job completed successfully.
This post-publication record completes the candidate evidence in the source
validation document; the released source and archives remain unchanged.

## Included changes

Studio adds monophonic pitch correction with independent A/B note keyboards,
Amount, Retune speed, and the shared Pitch blend control. All twelve notes
start enabled; correction starts off. An empty note set bypasses correction
without clearing manual transposition. Correction uses Studio's existing
alignment buffer; Live's fixed buffering remains zero.

The camera classifier accepts naturally curled unused fingers and resting
thumbs in numbered poses. It retains the 520 ms numbered hold, 650 ms
deliberate-fist hold, latching, and interrupted-frame reset. Incomplete or
invalid landmark frames no longer terminate the camera through the overlay.

## Automated results

| Check | Result |
| --- | --- |
| Live and Studio compilation | Passed on macOS, Windows, and Linux |
| JavaScript browser/companion suite | 204 tests passed on each platform |
| Native/browser preset interoperability | 12 round trips and 29 rejection cases passed on each platform |
| Native CTest suite | macOS 5/5; Windows 5/5; Linux 7/7 |
| Native core DSP suite | 30 tests, including 11 correction cases |
| Native Live editor | 1,016 assertions, including 537 correction checks |
| Native Studio editor | 1,020 assertions, including 541 correction checks |
| VST3 pluginval | Passed on Linux |
| Installed macOS AU view suite | 4 view/lifecycle cases passed |

The browser suite includes 17 rendered correction tests, six editor DOM-fixture
tests, 20 classifier/controller tests, and 20 companion-page tests. The DOM
fixtures exercise the actual editor and preset storage; they do not measure
browser layout. Actual native editor screenshots were inspected at normal
size and the minimum Single/Blend sizes.

The earlier candidate's Mac companion test raced JUCE's separate timer
countdown thread after a fixed 45 ms wait. The final test uses an observed
50 ms timer barrier with a 1000 ms deadline. Exact command ordering,
message-thread delivery, revocation, and teardown assertions remain in place.
The production companion dispatch code was not changed. The final Mac test
passed.

## macOS distribution and installed editors

All four Live/Studio AU/VST3 bundles passed Developer ID signing, accepted
Apple notarization, stapling, and extraction/integrity verification.

- Apple submission: `3ab3200b-da00-4e2b-91c1-4b87a6a7296a`.
- Notarization result: **Accepted**; the notarization log reports no issues.
- Both Audio Units passed `auval`.
- Universal `arm64` and `x86_64` architecture checks passed.
- The extracted package's actual Live and Studio Cocoa editors were loaded
  and rendered in mono and stereo, including initialize/uninitialize/reopen
  lifecycle checks. The Studio image was also visually inspected.

These are automated host and distribution checks. They do not replace a new
Logic session test on Jesse's Mac, establish that every DAW is compatible, or
remove Logic's separate Audio Unit sandbox permission requirements.

## Public archive verification

The workflow artifact ZIPs were downloaded and their sizes and SHA-256 hashes
checked against GitHub's artifact metadata. Each inner package then passed
`alpha-release.py`'s verification for the exact source commit, clean-source
provenance, notices, JUCE pin, camera runtime, and plug-in binary hashes.
The macOS package also contains the successful distribution evidence.

Each public release asset's size and digest matches its verified inner
package. The generated checksum manifest also matches the public
`SHA256SUMS.txt` asset digest.

| Public archive | Bytes | SHA-256 |
| --- | ---: | --- |
| `Amp_Playground_0.1.0-alpha.7_macOS.zip` | 116,614,924 | `037668a27c3ce61508b115bb8d8c1701b79d14daff4dc88a52d5ad5ffa753fbb` |
| `Amp_Playground_0.1.0-alpha.7_Windows.zip` | 27,540,734 | `24b715e0c9fd2e9b8e474673a09ca0b9b1f0d6216a6a1210c07d09ee94cf5767` |
| `Amp_Playground_0.1.0-alpha.7_Linux.zip` | 31,179,641 | `cdb3d60358bfc5d076350d0b3d97ffd96a1b31d2e7f9f6c095a45c0e3f4cc4f0` |

`SHA256SUMS.txt`: 317 bytes; SHA-256
`529cf71f9f153a9957ad5f02d345df32b1c5e36b84c4d91414eb6cd42288c45d`.

## Download-page image

`dist/amps/plugin-alpha/amp-playground-studio-alpha7.png` is an actual native
Studio editor capture from the successful final Linux run, not a mockup.
It is 1500 × 1140 pixels, 212,591 bytes, with SHA-256
`8ef05e7ed870a925f2773cf64121460402ded80bf378ac2714b14997d1d83c9f`.
It shows enabled and excluded notes, both correction panels, and the draggable
signal chain. Labels and controls remain legible at the minimum editor size.

## Remaining real-world evaluation

- The relaxed gesture fixtures cover natural curls, resting thumbs, all ten
  three-finger combinations, rotation/mirroring, modest depth uncertainty,
  and jittered holds. They are articulated synthetic landmarks. Jesse's new
  live-hand recognition on the updated build has not yet been measured.
- Correction is for one pitched note at a time. Perceptual quality on Jesse's
  vocal or guitar recordings and arbitrary polyphonic correction are not
  established by the synthetic signal tests.
- Studio's reported fixed delay is 2048 samples at 44.1/48 kHz and 4096 at
  96 kHz. Pitch acquisition, retune response, device buffers, and physical
  monitoring latency are separate. The faster Live correction pass remains
  future work.
- New portable format-3 exports require alpha.7 or later. Existing format-1/2
  files and old 64/65-parameter sessions migrate with correction off and all
  notes enabled.

After installing alpha.7, close old companion tabs and reopen the companion
from the updated plug-in. The controller is embedded in the plug-in; an old
open companion does not acquire the new classifier from the public website.
