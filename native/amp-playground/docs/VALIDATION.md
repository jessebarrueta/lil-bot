# Native build validation

This record separates measured DSP behavior from host validation and real
monitoring performance. A passing result applies to the tested source revision;
a workflow definition or an earlier development run is not final-release proof.

## Alpha.8 candidate: live input and target notes

Alpha.8 adds transient pitch telemetry to Studio and the browser Correction
keyboard. Input is the nearest qualified note entering each Pitch stage;
target is the selected allowed destination, including manual transposition.
The display is independent of the allowed-note mask and still works with
correction off, zero Amount, or an empty mask. Target is hidden when
correction cannot contribute. No parameters, portable fields, latency, or
persistent state were added; Live's audio path is unchanged.

- **Passed locally:** 211 browser/companion tests, including 20 rendered
  correction tests, 8 production-editor DOM-fixture tests, and opt-in
  worklet telemetry at no more than 20 Hz. Tests cover excluded input keys,
  moving targets, same-note markers, independent sides, focus/slot isolation,
  monitor-only exact waveform equality, stopped/silent/hidden clearing,
  timestamp expiry, epoch changes, and retired-bank rejection.
- **Passed locally:** all 36 native core tests compiled with C++17. New
  monitor tests compare exact rendered waveforms with monitoring on/off,
  check per-side Pitch-stage frequencies and target exclusion, cover both
  recall banks/reset/reprepare, preserve Live's zero latency, and exercise
  rates/blocks/stereo/noise/silence. The allocation guard covers monitoring
  changes, readings, rendering, routing, and recall.
- **Pending:** the exact final source revision's JUCE wrapper/editor tests,
  three-platform build/host checks, packaged archive verification, and Mac
  Developer ID/notarization/stapled-ticket/installed-AU checks. Added tests
  and the previous release's successful run are not evidence for this new
  revision. CI publication remains gated on every required result.
- **Not established:** detection reliability on every real recording, or
  correction of chords. The display intentionally clears unqualified notes
  and reports an intended target rather than measuring the output pitch.

Alpha.7's final source `79e2a48ebc8e59f68d0edcd961571063dba305a2` passed
[run 47612092053](https://github.com/jessebarrueta/lil-bot/actions/runs/47612092053)
on all three platforms and shipped with verified public packages. That
completed the pending final gates recorded in the historical section below.
Full alpha.7 release evidence is in the repository's
`deployment/amp-alpha7-release-validation.md`.

## Alpha.7 candidate: correction and relaxed gesture validation

Alpha.7 adds Studio-only monophonic correction, independent A/B allowed-note
keyboards, and portable format 3. Correction shares the existing Pitch stage,
Pitch blend control, and Studio alignment buffer. Live's fixed buffering is
unchanged. The 65 released host parameters keep their IDs, indices and AU
hints; 30 appended controls use hint 3. Existing format 1/2 files and DAW
states migrate with correction off and all 12 notes enabled. The camera
classifier now separates naturally curled unused fingers from the stricter
closed-fist test, while retaining the existing hold and release timing.

- **Passed locally:** all 204 browser/companion tests, including 17 rendered
  pitch-correction signal tests and 49 preset/portable-file tests. Coverage includes
  the 93-parameter native/browser range contract, all factory defaults,
  independent A/B and slot keyboards, empty-note sets, value-based tone
  identity, nested-array ownership, and atomic malformed-note rejection.
  Six DOM-fixture tests run the real browser editor and preset storage,
  including keyboard clicks, reset, A/B and tab recall, empty note choices,
  and focus navigation. These fixtures do not measure browser layout.
  `Parameters.cpp` also passed a C++17 syntax check with warnings as errors.
- **Passed locally:** all 30 native core tests compiled with C++17, including
  11 correction cases. Rendered fixtures cover allowed-note and octave-wrap
  targets, manual transposition, Amount versus Pitch blend, independent A/B,
  speed and note edits, harmonic input, noise/silence, anti-phase stereo,
  44.1/48/96 kHz, odd blocks, and Pitch-before-Synth routing. Tested steady
  tones landed within 0.5 cent at the scan's 0.5-cent resolution. The render,
  automation, routing, and recall heap-allocation checks also passed.
- **Passed on the first candidate:** [run 47610825410](https://github.com/jessebarrueta/lil-bot/actions/runs/47610825410)
  tested source `0244821c065229883171e4193b668232c6db39ab`. Both products
  compiled on all three platforms. Windows and Linux passed all their gates,
  including the actual native/browser codec's 12 round trips and 29 shared
  rejection cases. Native tests checked the old host indices and AU hints,
  independent keyboards and tabs, automation isolation, DAW state restore,
  and 64/65-parameter legacy migration. Linux's actual Live/Studio editor
  tests passed 1,016/1,020 assertions, including 537/541 correction checks;
  normal and minimum-size screenshots were inspected. Linux pluginval passed.
- **First candidate's Mac failure:** audio, state, and preset tests passed,
  but the companion test failed its ordered message-thread delivery assertion
  after a single 45 ms timer wait. Signing, notarization, and installed-AU
  gates did not run. This candidate was not published. Its evidence does not
  validate the follow-up gesture changes or the final Mac package.
  The follow-up replaces the sleep assumption with an observed timer-dispatch
  barrier: the pinned JUCE TimerThread advances timer countdowns separately
  from `callPendingTimersSynchronously()`. The test now gives both delivery
  and no-delivery assertions a confirmed timer-dispatch opportunity, with a
  bounded deadline below the stale-command limit. Exact command ordering,
  message-thread checks, revocation assertions, and production delivery code
  remain intact; this is a test synchronization fix.
- **Passed locally for relaxed gestures:** 20 camera tests cover natural
  curled fingers and resting thumbs, all ten three-finger combinations,
  rotations/mirroring, moderate depth uncertainty, and jittered stable holds.
  Loose cups, ambiguous thumbs, invalid or clipped landmarks, and edge-on
  hands do not become Clean. The 520 ms numbered and 650 ms fist holds, and
  the requirement for uninterrupted accepted frames, remain unchanged.
  The actual controller also runs with an overlay fixture: null, sparse,
  incomplete, or nonfinite landmark frames clear the overlay and break the
  hold without closing the camera. Genuine detector failures still stop
  capture and report an error.
- **Pending:** the final source revision's three-platform tests, extracted
  package checks, and Mac signing/notarization/installed-AU gates. The public
  release is blocked unless that exact revision passes all these gates.
- **Not established:** perceptual quality on Jesse's recordings, reliable
  correction of arbitrary polyphonic material, or physical input-to-output
  monitoring latency. Correction is intended for one pitched note at a time;
  retune speed does not describe note-detection or device latency. Jesse's
  supplied screenshots establish camera connection and landmark capture in
  the older build, and difficult recognition of natural 1–4 poses. The new
  classifier's articulated synthetic fixtures are not a live-hand retest;
  recognition on the updated plug-in still needs that real-camera check.

The following sections preserve earlier-version evidence and diagnoses.

## Alpha.6 candidate: validation in progress

Alpha.6 adds native drag/drop for the eight signal stages, retaining
Earlier/Later, and improves the camera companion's connection retry and
disabled-control explanations. Camera-module loading is deferred until an
explicit Enable camera action; opening or reconnecting never starts capture.
It also fixes the confirmed session-fragment encoding error described below.
The numeric product version stays `0.1.0`, all 65 host parameters remain
unchanged, and portable format version 2 still works with alpha.4 or later.
Visible version labels and public archive/tag names identify `0.1.0-alpha.6`.

- **Passed locally after the launch-link fix:** all 166 browser/companion
  JavaScript tests, including 31 targeted camera tests (20 companion and 11
  classifier/camera tests). The connection-fragment, retry, disabled-state
  and on-demand camera loading cases pass. The 12 release/macOS distribution
  tests passed before this follow-up; their distribution code is unchanged.
- **Pending:** native drag/editor tests and the exact alpha.6 source revision's
  three-platform build, host, package and release gates. Added regression
  tests are not a recorded pass until that matching validation completes.
- **Not established:** physical-camera recognition or successful capture on
  Jesse's Mac after the fix. The confirmed connection failure is separate
  from permission, capture and recognition testing.

The earlier alpha.6 candidate
[`159678d4055674878d0f20caee6f57283d318448`](https://github.com/jessebarrueta/lil-bot/commit/159678d4055674878d0f20caee6f57283d318448)
started [run 47592391944](https://github.com/jessebarrueta/lil-bot/actions/runs/47592391944).
New screenshot evidence arrived after that candidate's 164 JavaScript tests
and 12 distribution tests had passed locally. The workflow was cancelled
before compilation, signing or publication; no release pass is claimed.

Publication still requires every platform's gates, Developer ID signatures
on all four macOS bundles, accepted Apple notarization, verified stapled
tickets, ZIP extraction/integrity checks, and actual installed AU Cocoa views.
The alpha.5 results below apply to alpha.5; they do not validate alpha.6.

### Confirmed camera companion launch-link failure

Jesse's screenshot showed the launch fragment as `#session%3D<token>`.
JUCE's parsed URL serialization had escaped the `=` separator; the companion
expected `#session=<token>` and treated the session as missing. It therefore
could not authenticate, leaving the camera control disabled before any
camera permission or capture attempt. This establishes the cause of this
disabled-control report, not the earlier blank Studio editor.

The native launcher now uses `juce::URL::createWithoutParsing` to preserve
the canonical fragment. The companion strictly accepts canonical and legacy
encoded forms while retaining token validation. Reopening the companion from
the updated plug-in provides a fresh connection. The JavaScript regressions
above cover parsing and connection behavior; native regression/platform tests
and physical-camera checks remain separate validation requirements.

## Alpha.5: published automated evidence and Logic installation

Release source
[`84422c02233ab0d22c3c71f2683ce962d09ee520`](https://github.com/jessebarrueta/lil-bot/commit/84422c02233ab0d22c3c71f2683ce962d09ee520)
passed [CI run 47585509272](https://github.com/jessebarrueta/lil-bot/actions/runs/47585509272)
and was published as alpha.5. All three platform build jobs passed. The macOS
job verified Developer ID signatures, an **Accepted** Apple notarization
submission, stapled tickets and the extracted archive. It installed that
package and exercised the actual Live and Studio AU Cocoa editors in mono
and stereo. These are completed alpha.5 results, separate from the earlier
failed distribution runs below.

Jesse subsequently reported **no installation errors** with alpha.5, and his
Logic screenshot showed the **full Amp Playground Live editor**. This records
a successful installation/editor check on his Mac. It is not a physical-camera,
listening-quality or audio-interface latency test, and it does not identify the
original blank Studio window's cause. The later disabled-camera report is
explained by the confirmed launch-link encoding error recorded above.

Each published archive includes `BuildManifest.json` with its source commit,
clean-source flag, pinned dependency revision and executable hashes. The
macOS manifest records the Developer ID signature type, accepted notarization
submission ID, verified stapling and archive round-trip results. Matching CI
artifacts retain notarization reports and native editor images;
`SHA256SUMS.txt` identifies the published ZIPs. Release preparation rejects
absent or incomplete evidence. The AU Cocoa host test does not reproduce
Logic's sandbox or Gatekeeper UI; Jesse's installation result is recorded
separately above.

## macOS downloaded-install investigation — 2026-12-05

Jesse reported Gatekeeper verification alerts, Logic's separate Audio Unit
sandbox prompt, and a blank Studio editor. He confirmed approving the sandbox
prompt. Rejecting that prompt therefore does not explain his blank window.

Inspection of the published alpha.4 ZIP found no
`Contents/_CodeSignature/CodeResources` in either AU bundle; both VST3 bundles
contain it. Pinned JUCE signs VST3 automatically, while AU signing was only
triggered by the copy-after-build step that this project disables. The fix adds
explicit development AU bundle sealing and strict all-architecture verification.
This is a confirmed integrity gap, not proof of the blank editor's root cause.

The first strict macOS install gate in
[run 47557394138](https://github.com/jessebarrueta/lil-bot/actions/runs/47557394138)
accepted the repaired AU seal and rejected Live VST3 with "a sealed resource is
missing or invalid". Pinned JUCE seals VST3 before its POST_BUILD moduleinfo
removal/generation; without the copy step, there was no final reseal. Final
development sealing now covers both formats after those resource operations.
The new AU Cocoa test compiled, but this first run correctly stopped before
installation and editor testing. No view-test pass is claimed by that run.

New checks cover source/install/archive signature integrity and actual installed
AU Cocoa view loading and rendering. Public Mac releases from alpha.5 require real
Developer ID signatures and accepted/stapled notarization. The matching alpha.5
CI evidence and Jesse's later successful Logic installation/editor result are
recorded above; they are not retroactive alpha.4 passes. See
[MACOS_DISTRIBUTION.md](MACOS_DISTRIBUTION.md).

## Alpha.4 editable presets: published automated evidence

Source `d15ee13fd0dd42c60ece6e5c07c0001b898bf9a1` passed
[CI run 47492824718](https://github.com/jessebarrueta/lil-bot/actions/runs/47492824718)
and was published as alpha.4. All three platform builds passed 155 browser and
companion tests, ten actual browser/native file round trips, and the native
state/core/codec suites. Linux's two direct editor suites and pluginval passed;
macOS universal architecture checks and both `auval` runs passed. Those checks
did not test browser-downloaded Gatekeeper approval or actual Mac AU Cocoa views.

The automated tests cover the following new behavior:

- Original 64 parameter IDs/indices remain stable, and the appended
  `tone.mode` uses its own newer AU version hint. Old DAW state restores
  Blend without changing its A/B settings or loading a different slot.
- Single plays chain A while retaining B and Morph. Morph automation in
  Single cannot make B audible; returning to Blend restores the saved mix.
  Exercise switching while audio is running in both Live and Studio.
- Direct user edits to a selected preset persist when switching tabs or
  recalling with keys/camera commands. Ordinary host automation does not
  rewrite saved slots. Output/Clean stay local. Test sliders, typed values,
  choices, toggles, names, order, factory choices and explicit Store/copy.
- Editor identity and all five saved sounds survive DAW-state restoration.
  Opening a legacy detached current sound does not overwrite or recall a
  tab. Importing a bank keeps that current sound and detaches editing from
  the replacement bank until an explicit selection or Store.
- Strict version 1 files with 62 portable parameters import as Blend.
  Version 2 files require all 63 parameters, including valid `tone.mode`.
  Mixed Single/Blend presets and banks round-trip through actual browser
  and native files. Invalid mode values and mismatched version/parameter
  combinations must fail before any slot or current sound changes.
- All three native build/test jobs, browser and companion tests, actual
  JavaScript/C++ file exchange, both Linux desktop editor suites, both
  universal macOS Audio Unit validations/architecture checks, and Linux
  pluginval remain release gates. Package source revision, clean-state flag,
  binary hashes and exact release notices must match that tested commit.
- A browser smoke check completed tab editing, mode switching, retained B/Morph
  settings, page-reload persistence, and a bank download. The final manual bank
  reimport was interrupted by a browser connection failure; automated file
  interoperability passed. Physical guitar/interface and camera recognition
  remain separate hands-on checks. The subsequent Logic report is recorded above.

The historical evidence below applies only to its recorded earlier versions.
It does not validate alpha.4's mode, editing or migration changes, or later
release updates.

## Alpha.3 preset portability: historical development evidence and gates

Development checks on 2026-12-04 (America/Los_Angeles) passed 135 browser
amp tests, all 18 core DSP groups, the standalone native preset codec
self-tests, and eight actual JavaScript/C++ file round trips with malformed-file
rejection cases. The round trips exercised the complete 62-parameter portable
payload and routing, including fractional pitch cents, discrete settings,
names and five-slot banks. A browser smoke check completed an actual current-tone
download. Browser import confirmation and the full native GUI/host checks were
not completed in that development pass.

The final source snapshot must independently pass its matching CI run.
Changes reconstructed after development validation are not covered by those
earlier passes. Publication is gated on:

- All three platforms compiling both products and passing the five standard
  native CTest suites: DSP core, Live wrapper, Studio wrapper, camera bridge,
  and preset codec.
- All browser amp suites and the camera companion suite on each platform,
  plus real file exchange through the just-built `AmpPresetFileTests`
  executable and the browser codec.
- Both real desktop editor suites on Linux under Xvfb, including the seventh
  Presets tab and its controls.
- Both macOS Audio Unit validations and universal-architecture checks, and
  Linux pluginval v1.0.4 at strictness 5.
- Release ZIP source-commit/clean-state checks, binary hashes, and exact
  matching release notices and `docs/PRESET_FILES.md`.

Use the actual matching workflow results to establish which final-snapshot
gates passed. For this alpha.3 snapshot, Logic on Jesse's Mac, physical
guitar/interface round-trip measurements, physical-camera recognition and a
full manual browser/native listening pass were separate checks. No alpha.3
editor screenshot or
end-to-end host result is implied by the alpha.2 record below.

## Alpha.2 development record

The following measurements and outcomes were recorded on 2026-12-03
(America/Los_Angeles) before portable preset files were added.

## DSP fixtures

The framework-independent core passed **18 test groups** on Linux
x86_64 / GCC 14.2. The cases cover immutable parameter IDs, factory bounds,
complete route serialization, delay measurement, linear A/B blending,
block-boundary invariance, stereo-linked gating, creative post-reverb gating,
mono note tracking, independent oscillator octaves, spectral transposition,
stereo isolation, Live pitch-stage transparency, nonfinite input handling,
allocation-free rendering/control changes, warm Studio recalls, the low-E
clean tracking reference, and a sample-rate/block-size matrix.

An AddressSanitizer + UndefinedBehaviorSanitizer run passed the 17 groups
present before the final transient-characterization fixture was added; the
core code was unchanged except for a clarifying comment.
LeakSanitizer cannot run under this environment's tracing setup; that run used
`ASAN_OPTIONS=detect_leaks=0`. It does not constitute a leak check.

### Delay and tracking

| Fixture | Observed result |
| --- | --- |
| Live clean-comparison impulse, 44.1 / 48 / 96 kHz | 0 samples of fixed buffering |
| Studio neutral/disabled pitch and clean comparison, 44.1 kHz | 2,048 samples / 46.44 ms |
| Studio neutral/disabled pitch and clean comparison, 48 kHz | 2,048 samples / 42.67 ms |
| Studio neutral/disabled pitch and clean comparison, 96 kHz | 4,096 samples / 42.67 ms |
| Controlled 82.4069 Hz synth tracker | First estimate by 37.33 ms; steady error +0.011 cents |
| Controlled 220.3 Hz synth tracker | First estimate by 37.33 ms; steady error −0.017 cents |
| Controlled 997.3 Hz synth tracker | First estimate by 37.33 ms; steady error +0.365 cents |
| Studio octave-down single notes, 220.3 and 337.1 Hz | Expected shifted peaks within 5 cents |
| Studio octave-down 220 / 330 Hz chord | Both 110 / 165 Hz components retained within 10 cents |
| Studio rapid/routing recall with sustained input | Minimum 10-ms RMS 0.04942; steady baseline 0.04997 |

These synthetic fixtures do not establish accuracy or response distributions
on every real guitar technique. Bends, hammer-ons, soft attacks, noise and
chords require listening and instrument tests. The synth estimates a single
fundamental; it is not a polyphonic note recognizer.

Active spectral pitch shifting is not a pure sample delay: the analysis
window spreads transient energy around its nominal timestamp. A warmed
48-kHz octave-down impulse had its peak at approximately 2,016 samples, with
low-level energy earlier in the window. The 2,048-sample report is the
algorithm's nominal alignment, not a promise that every shifted transient is
an exact delayed copy. Neutral/disabled paths use the exact alignment delay.

### Rendering cost

The sample callback instrumentation observed no heap allocations while
rendering, automating controls or rapidly changing routes/presets. Buffers are
allocated before rendering. This checks the common core; it is not a blanket
claim about every host/framework call.

A shared Linux-container benchmark at 48 kHz and 64-frame stereo callbacks
measured Live mean **0.0775 ms**, 99.9th percentile **0.3279 ms**, against a
1.333-ms deadline. Studio mean was **0.3015 ms**, with a **1.4888-ms** 99.9th
percentile: its FFT bursts exceeded that deadline. Some Live 32-frame cases
also exceeded the desired headroom/deadline in the shared executor.

These timings are diagnostic, not a guaranteed device result. Use larger
buffers for Studio or offline processing, and profile the full plug-in on
the target Mac/interface. Neither this run nor a zero latency declaration
proves physical round-trip latency or sustained absence of underruns. The
under-10-ms added-processing target and variable synth response remain
separate measurements.

## Native wrapper and platform gates

This section records the alpha.2 development snapshot. The alpha.5 section
above records the later signing, installed AU editor and Jesse's Logic results.

The wrapper tests exercise all 64 automatable IDs and AU version hints,
mono/stereo bus layouts, complete session and five-slot restore, routing,
malformed state, synchronous host state requests during recall, changing
block sizes/rates, nonfinite input, automation, stable latency and aligned
unity host bypass. Performance controls recall the complete saved slot,
re-enable effects after Clean comparison, and preserve output gain. Editor
checks exercise both directions of parameter attachments and inspect actual
native snapshots.

The camera bridge suite exercises all embedded asset routes, including the
14,665,716-byte WASM, and checks session authentication, Origin/Host validation,
client/instance isolation, replay rejection, bounded requests and command
queues, message-thread delivery, stale-command expiry, and shutdown during a
partial request or abandoned large download. Its background-host teardown
regression checks that destruction drains an active callback and discards
pending commands without requiring the main thread to pump messages.

The JavaScript suites use controlled hand landmarks and browser/transport
fixtures. They cover recognition and hold timing, uncertain-hand behavior,
camera permission/cancellation, hidden-page cleanup, keyboard filters,
serialized controls, stale events, and companion disconnect behavior. These
tests do not establish recognition quality with a physical camera.

Record actual outcomes here when each gate finishes. A CMake target or
workflow file does not by itself prove a successful platform build.

- Linux VST3 compilation: both Live and Studio built successfully.
- Native CTest: all four suites passed (18 DSP groups, both wrapper suites,
  and the camera companion bridge suite).
- Camera JavaScript: all 20 tests passed (11 classifier/lifecycle tests and
  nine companion-controller tests).
- Browser-to-native smoke: the actual loopback companion authenticated and
  applied Slot 3, top-row 0 (Clean), numpad 5, then Slot 1 to a native processor.
  The native trace confirmed Clean changed from off to on and back off on slot
  recall. Disconnect disabled the browser controls. This cloud browser had no
  WebGL; its camera-unavailable message and continuing manual controls were
  verified, but MediaPipe inference with a physical webcam was not run here.
- Linux pluginval v1.0.4, strictness 5: both real VST3 bundles passed editor,
  processing, state, automation and bus-layout checks.
- Native editor: five host/control/state binding checks and 114 focused-key
  assertions passed for each product, plus no-focus-grab checks on editor
  creation/showing. They cover top-row/numpad 0–5, modifiers, held-key repeats,
  focus loss, editable controls, child events, shortcut disable, and Store
  cancellation. All six pages were captured at 1000×760 and 880×680 in both
  products; Camera / keys and the compact synth page were visually inspected.
- macOS universal AU/VST3 and `auval`: use the result of the matching macOS
  workflow job; the Linux measurements above do not establish a Mac result.
- Windows VST3: use the result of the matching Windows workflow job.
- Logic on Jesse's Mac and physical audio-interface loopback: not run here.
- Physical camera and gesture control inside a DAW: not run here.
- Developer ID signing/notarization: not configured for this development build.
