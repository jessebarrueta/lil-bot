# Amp Playground alpha.8 — published release validation

Verified on December 5, 2026 (America/Los_Angeles).

- [Public alpha / pre-release](https://github.com/jessebarrueta/lil-bot/releases/tag/amp-playground-v0.1.0-alpha.8), release ID `470947845`.
- [Exact source](https://github.com/jessebarrueta/lil-bot/tree/f7390cfbe9bb5a7de9cc4fe8a586eb07b38a2e9e/native/amp-playground): `f7390cfbe9bb5a7de9cc4fe8a586eb07b38a2e9e`.
- [Successful build and publication run](https://github.com/jessebarrueta/lil-bot/actions/runs/47615639841): `47615639841`.

The release is public, marked pre-release, and its tag resolves to that exact
commit. All three build jobs and the publication job completed successfully.
This post-publication record completes the candidate evidence without
modifying the released source or archives.

## Included changes

Studio's Correction keyboard now displays the nearest detected input note
with a blue circle, key highlight and underline, and its allowed correction
target with an orange diamond. Text readouts include each note's octave.
Input remains visible on excluded keys and when correction is off. The two
roles remain distinct when they occupy the same white or black key.

Each visible A/B Correction panel monitors the signal entering its own Pitch
stage. The target accounts for manual transposition and the allowed-note set.
It is an intended destination, not a measurement of the processed output.
Correction off, zero Amount, zero Pitch blend, or an empty allowed-note set
suppresses the target while still permitting input monitoring.

Transient telemetry clears on silence, bypass/Clean, and stopped audio
callbacks; closing or hiding the monitor does not leave an old reading to
reappear on reopening. The browser uses the same input/target distinction,
with guarded message epochs and expiry so old banks cannot republish stale
readings. The browser companion and gesture behavior are otherwise unchanged.

The monitor reuses the detector and does not add audio buffering or change
rendered audio. Live keeps its existing latency and does not run this Studio
monitor. No host parameters, saved preset fields or file formats were added.
Portable format-3 presets remain compatible with alpha.7 and later.

## Automated results

| Check | Result |
| --- | --- |
| Live and Studio compilation | Passed on macOS, Windows, and Linux |
| JavaScript browser/companion suite | 211 tests passed on each platform |
| Native/browser preset interoperability | 12 round trips and 29 rejection cases passed on each platform |
| Native CTest suite | macOS 5/5; Windows 5/5; Linux 7/7 |
| Native core DSP suite | 36 tests passed |
| Native Live editor | 1,067 assertions, including 45 monitoring-isolation checks |
| Native Studio editor | 1,703 assertions, including 671 real-audio pitch-monitor checks |
| VST3 pluginval | Both plug-ins passed Linux strictness 5 |
| Installed macOS AU view suite | 4 view/lifecycle cases passed |
| Local distribution scripts | 12 Python tests passed |

The monitor tests exercise actual rendered audio, A/B independence, excluded
and same-note indicators, white/black keys, silence and noise, reset/reprepare,
host bypass, stopped callbacks, fast close/reopen, preset-bank changes,
unchanged state/automation and bit-identical audio with monitoring toggled.
Core checks include sample-rate and host-block variation, stereo handling,
FFT dormancy for monitor-only operation and no heap allocation in rendering.

Native UI checks inspect painted pixels from the actual JUCE editor. Normal,
minimum Single/Blend and same-note/excluded-sharp captures were visually
reviewed. Labels, eligibility marks, focus outlines and live markers remain
separate without clipping. Browser DOM fixtures check behavior and state,
not browser layout or camera recognition on a new live recording.

## macOS distribution and installed editors

All four Live/Studio AU/VST3 bundles passed Developer ID signing, accepted
Apple notarization, stapling, and package extraction/integrity checks.

- Apple submission: `2d640a95-6cd6-4cb8-942a-6f7683e17b44`.
- Notarization result: **Accepted**; the notarization log reports no issues.
- Both Audio Units passed `auval`.
- Universal `arm64` and `x86_64` architecture checks passed.
- The extracted package's actual Live and Studio Cocoa editors loaded and
  rendered in mono and stereo, with initialize/uninitialize/reopen checks.
  The installed Studio editor capture was also visually reviewed.

These automated host checks do not constitute a new Logic session test on
Jesse's Mac. Logic's separate Audio Unit sandbox permission remains separate
from Developer ID signing and notarization.

## Public archive verification

Downloaded workflow artifact ZIPs matched GitHub's reported byte sizes and
SHA-256 digests. Each inner archive then passed `alpha-release.py` verification
of the exact clean source, notices, JUCE pin, camera runtime, and plug-in
binary hashes. The Mac archive includes successful distribution evidence.
Each public asset's size and digest matches its verified inner package.
The generated checksum manifest also matches the public asset's digest.

| Public archive | Bytes | SHA-256 |
| --- | ---: | --- |
| `Amp_Playground_0.1.0-alpha.8_macOS.zip` | 116,670,112 | `b90590bcd0638d92d69e6226d2087f0c4ee12f8b95f27f43ecea4e4fb78a28b9` |
| `Amp_Playground_0.1.0-alpha.8_Windows.zip` | 27,550,766 | `e502ac7c33ca397a70f5576edf741187974b27fdb9542372ef599447b136e0fe` |
| `Amp_Playground_0.1.0-alpha.8_Linux.zip` | 31,195,338 | `0d2099c74f2f4519cb7ee1b9502f44e90ebe7899e3aed21d8071c56eae3762b9` |

`SHA256SUMS.txt`: 317 bytes; SHA-256
`3f58f423141f46ec9981d79f641959885176ae8f315c9ceb22c5e69e9a02d630`.

## Download-page image

`dist/amps/plugin-alpha/amp-playground-studio-alpha8.png` is the actual native
Studio pitch-monitor capture from the successful Linux run. It is 1500 × 1140
pixels, 209,108 bytes, with SHA-256
`0f48be3fbb3238ae257046bbadc104afb5cbb9972a08657c8ef7d35dea648f31`.
It shows incoming A4 on both sides: excluded A still highlights blue on A,
whose target is G#4; B allows A4 and shows both roles on that key.

## Practical limits

- Pitch monitoring and correction follow one pitched note at a time. Start
  with a dry vocal or single-note guitar line; chords and full mixes are not
  a reliable note-selection guide.
- Input means the signal arriving at the Pitch stage. Earlier synth, delay
  or other stages can change what it sees; it is not always the raw track.
- The orange marker is the intended allowed target. Amount, Retune speed and
  Pitch blend affect how the audible output approaches it.
- Studio retains its existing fixed delay: 2048 samples at 44.1/48 kHz and
  4096 at 96 kHz. Acquisition and retune response are additional behaviors;
  this display adds no audio delay. The faster Live correction pass remains
  future work.
- Listening on Jesse's recordings, the new build in his Logic session, and
  further live-camera recognition evaluation remain real-world follow-up.
