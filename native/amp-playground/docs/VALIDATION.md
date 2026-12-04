# Native build validation

Development validation, 2026-12-03 (America/Los_Angeles). This record separates
measured DSP behavior from host validation and real monitoring performance.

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

The wrapper tests exercise all 64 automatable IDs and AU version hints,
mono/stereo bus layouts, complete session and five-slot restore, routing,
malformed state, synchronous host state requests during recall, changing
block sizes/rates, nonfinite input, automation, stable latency and aligned
unity host bypass. Editor checks exercise both directions of parameter
attachments and inspect actual native snapshots.

Record actual outcomes here when each gate finishes. A CMake target or
workflow file does not by itself prove a successful platform build.

- Linux VST3 compilation: both Live and Studio built successfully.
- Native CTest: all three suites passed (18 DSP groups plus both wrapper suites).
- Linux pluginval v1.0.4, strictness 5: both real VST3 bundles passed editor,
  processing, state, automation and bus-layout checks.
- Native editor: five host/control/state binding checks passed for each
  product. All five settings pages were captured at 1000×760 and 880×680 in
  both products, with value contrast and compact control sizing corrected.
- macOS universal AU/VST3 and `auval`: use the result of the matching macOS
  workflow job; the Linux measurements above do not establish a Mac result.
- Windows VST3: use the result of the matching Windows workflow job.
- Logic on Jesse's Mac and physical audio-interface loopback: not run here.
- Developer ID signing/notarization: not configured for this development build.
