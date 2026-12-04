# Amp Playground → Logic plug-in

**Recommended architecture:** one portable **C++ DSP core**, compiled to **WebAssembly inside an AudioWorklet** for the browser and to native code inside a **JUCE AUv2 audio-effect plug-in for Logic**, with an automatable **Morph** fader. Retain the existing interface through a locally bundled WebView editor. Add VST3 from the same engine after the Logic version passes its acceptance tests. Jesse's live-mode target is **under 10 ms of added plug-in latency**, with note-tracking response measured separately. This document is an implementation plan; the current release remains JavaScript/Web Audio and does not contain a native plug-in, a WASM audio-DSP port, a compiled `.component`, or Logic validation results.

Logic supports Audio Units, including AUv2 and AUv3. AUv2's `.component` packaging is a suitable first desktop target; VST3 is an additional format for other hosts. JUCE supports both formats and bindings between native parameters and web controls. [1][2][3]

## 1. Preserve the instrument we already have

The current source is a static ES-module application with a procedural Three.js interface. `audio.js` builds Web Audio graphs; `effects.js`, `dynamics.js`, and `presets.js` define normalized settings and saved sounds. The gate uses a custom AudioWorklet and separately testable JavaScript DSP. The guitar-synth and pitch-pedal additions use similar worklet/DSP splits. See [the playground overview](amp-studio.md), [audio graph](../dist/amps/playground/audio.js), [effect schema](../dist/amps/playground/effects.js), [dynamics schema](../dist/amps/playground/dynamics.js), and [preset storage](../dist/amps/playground/presets.js).

The important behavior is **two independently processed A/B signals**, not interpolation between effect coefficients:

`wet[n] = (1 − morph[n]) × chainA(input)[n] + morph[n] × chainB(input)[n]`

Each branch retains its own filter, delay, reverb, synth, and dynamics processing history. The gate/compressor controls and stage order are shared; the processing instances are independent. Keep the linear gain law: an equal-power crossfade would change the sound and level of correlated A/B signals.

The expanded default path is gate → compressor → guitar synth → pitch/octave → drive → tone filter → delay → reverb. Users may reorder every stage. Legacy six/seven-stage sounds must retain their existing relative positions while gaining disabled new stages. Do not silently reset a creative post-reverb gate.

For a fully wet, enabled pitch pedal placed before the synth, an **internal clean reference** from the bank input can feed the synth's note detector, provided no audible delay/reverb precedes the synth. Apply the pedal's known semitone/cents ratio to the synthesized oscillators afterward; envelope following and dry audio still come from the audible stage input. This preserves low-note recognition without trying to detect an already downshifted fundamental. Partial dry/shifted mixtures keep ordinary detection because the mixture contains competing fundamentals; preceding audible delay/reverb also keeps ordinary detection so the current clean note cannot replace an older echo. Port this reference branch inside the DSP engine; it does not require another Logic input or expose an additional host parameter.

The current engine also has:

- An 18 ms **time constant** for direct morph smoothing, rather than an 18 ms completed linear ramp.
- Separate, prepared A/B banks for complete sound/routing changes, with a 12 ms bank crossfade. Immediate new banks start fresh delay/reverb history; outgoing tails fade out. Queued banks with an enabled synth or pitch pedal process input while muted so their tracker and delay history can prepare before the cue.
- An immediate clean-comparison path with a 12 ms crossfade. It skips the effect chains but retains the input trim, final peak shaper, and master volume.
- Fixed input gain, drive compensation, per-branch ambience compensation, deterministic generated reverb impulses, and oversampled wave shaping. These contribute to the sound and should be part of reference comparisons.

The browser currently plays the supplied stem, its generated demo, or an imported audio file. **It does not capture live guitar input.** The native effect will instead receive live or recorded track audio directly from Logic; it should not run the browser loop player or request microphone access from its WebView.

## 2. Native architecture and editor reuse

**Recommended stack: portable C++ DSP + Emscripten/AudioWorklet + JUCE + bundled web editor.** JUCE's WebSliderRelay/WebSliderParameterAttachment can connect the existing HTML/Three.js fader to a native host parameter. A host update must also move the visual fader. The WebView support was introduced in JUCE 8; choose and pin a supported release when implementation starts, rather than assuming that version is current. [2][3]

| Build target | Compiled engine | Integration |
| --- | --- | --- |
| Browser playground | WebAssembly from the portable C++ core | A thin AudioWorklet adapter; existing HTML/Three.js controls |
| Logic | Native arm64/x86_64 from the same core | JUCE AUv2 wrapper, host parameters, local WebView editor |
| Other compatible DAWs | Native code from the same core | JUCE VST3 wrapper |

| Existing responsibility | Plug-in equivalent |
| --- | --- |
| Web Audio source and transport | Logic-owned audio buffers and host transport |
| Native AudioNodes and JS worklets | Native DSP running in the audio callback |
| `mixGains()` and two A/B graphs | Two persistent native chains, same linear output crossfade |
| `normalizeEffects` / dynamics / order | Shared schema and migration rules, implemented natively |
| Browser local storage | Versioned state saved by Logic, plus optional user preset files |
| Three.js and HTML editor | Embedded local assets, native parameter bridge, reduced rendering when hidden |
| Camera recognizer | Optional control source outside the audio callback |

Reusing the editor does not make browser AudioNodes into an AU engine. A first native version must port the gate, synth, filtering, drive, delay, reverb, and mixing. Browser compressor behavior, convolver normalization, resampling, and oversampling may differ from a convenient JUCE replacement. Use reference renders and listening tests; do not promise bit-identical output without evidence.

Keep the common core independent of JUCE, the DOM, and Web Audio. Its small interface should prepare buffers, reset state, accept validated parameter events, process channel buffers of arbitrary supported block sizes, and report fixed latency. Native and WASM builds should run the same reference fixtures. Start by porting the expensive custom processors, then replace browser AudioNodes as necessary for full engine parity. Numerical tolerances are still needed across compilers and math libraries; shared source is not an automatic bit-identical guarantee.

Emscripten explicitly supports C/C++ AudioWorklet processors compiled to WebAssembly. Its documentation also supports loading a WASM program into an existing AudioContext without requiring shared memory. A thin wrapper around a precompiled module is a suitable initial fit for this application. Compile/load and allocate before audio starts; process inside the audio rendering thread, without per-block heap growth, locks, network calls, or UI work. Pass continuous control through AudioParams or bounded native parameter events. Avoid sending each block through the browser main thread. [20][21]

WebAssembly primarily changes **computation cost and execution predictability**. It does not shorten an FFT window, a pitch detector's observation time, or interface buffers. The current pitch processor's 2048-frame window still represents 42.7 ms at 48 kHz if ported unchanged. Benchmark the complete worklet including buffer copies and parameter transfer; no browser speedup factor is established by this release.

Rust can compile to WebAssembly and can supply a native DSP core behind a narrow C ABI. For this project, C++ keeps the DSP and JUCE wrapper in one language, which is the simpler first path to both Logic and the browser. This is an integration recommendation, not a claim that C++ is inherently faster than Rust. iPlug2 and Faust remain alternatives with native/web targets, but neither automatically converts the existing graph. [11][12][22]

## 3. Parameter contract

Define immutable parameter IDs, units, ranges, defaults, and schema version before a public release. Host-normalized values map to these actual ranges. Use logarithmic mappings for frequency/time where useful; preserve the stored physical value. Parameter identity must not depend on a mutable sound name or its list position.

### Global controls

| Proposed ID | Existing state | Range / meaning |
| --- | --- | --- |
| `morph` | `morph` | 0–1; display A/B or 0–100%; default 0.25 |
| `output.gain` | `volume` | 0–1 linear gain; default 0.6; preserve current volume law |
| `effects.bypass` | `bypass` | Off/on clean comparison; default off |

`effects.bypass` is the playground's clean comparison, not necessarily the host's bypass. Define and test host bypass separately, including latency compensation. Do not relabel the current normalized volume as a dB value without a deliberate conversion.

### Independent Tone A / Tone B controls

Expose every row twice under the IDs shown. Defaults come from the selected model via `effectDefaults()`; the initial models remain Warm room and Orbit.

| Tone A ID | Tone B ID | Existing per-side field | Actual range / choices |
| --- | --- | --- | --- |
| `a.drive` | `b.drive` | `drive` | 0–1 |
| `a.tone.cutoff` | `b.tone.cutoff` | `tone` | 200–12,000 Hz |
| `a.delay.mix` | `b.delay.mix` | `delay` | 0–0.8 |
| `a.delay.feedback` | `b.delay.feedback` | `feedback` | 0–0.8 |
| `a.delay.time` | `b.delay.time` | `delayTime` | 0.04–1.5 s |
| `a.delay.sync` | `b.delay.sync` | `delaySync` | Off/on |
| `a.delay.division` | `b.delay.division` | `delayBeats` | 0.25, 0.5, 0.75, 1, 1.5, 2 quarter-note beats |
| `a.reverb.mix` | `b.reverb.mix` | `reverb` | 0–0.8 |
| `a.pitch.enabled` | `b.pitch.enabled` | `pitchEnabled` | Off/on |
| `a.pitch.semitones` | `b.pitch.semitones` | `pitchSemitones` | −24 to +12 semitones; integer |
| `a.pitch.cents` | `b.pitch.cents` | `pitchCents` | −100 to +100 cents |
| `a.pitch.mix` | `b.pitch.mix` | `pitchMix` | 0–1 dry/shifted guitar balance |
| `a.synth.enabled` | `b.synth.enabled` | `synthEnabled` | Off/on |
| `a.synth.mix` | `b.synth.mix` | `synthMix` | 0–1 |
| `a.synth.wave` | `b.synth.wave` | `synthWave` | Oscillator 1: saw, pulse, triangle, sine |
| `a.synth.octave` | `b.synth.octave` | `synthOctave` | Oscillator 1: −1, 0, +1 |
| `a.synth.wave2` | `b.synth.wave2` | `synthWave2` | Oscillator 2: saw, pulse, triangle, sine |
| `a.synth.octave2` | `b.synth.octave2` | `synthOctave2` | Oscillator 2: −1, 0, +1 |
| `a.synth.detune` | `b.synth.detune` | `synthDetune` | Oscillator 2: −25 to +25 cents |
| `a.synth.oscMix` | `b.synth.oscMix` | `synthOscMix` | 0–1 oscillator 1/2 balance |
| `a.synth.cutoff` | `b.synth.cutoff` | `synthCutoff` | 120–8,000 Hz |
| `a.synth.resonance` | `b.synth.resonance` | `synthResonance` | Q 0.5–6 |
| `a.synth.attack` | `b.synth.attack` | `synthAttack` | 0.002–0.4 s |
| `a.synth.release` | `b.synth.release` | `synthRelease` | 0.02–1.2 s |
| `a.synth.glide` | `b.synth.glide` | `synthGlide` | 0–0.2 s |

### Shared dynamics

| Proposed ID | Existing field | Actual range / choices |
| --- | --- | --- |
| `gate.enabled` | `dynamics.gate.enabled` | Off/on |
| `gate.threshold` | `dynamics.gate.threshold` | −90 to −15 dB |
| `gate.attack` | `dynamics.gate.attack` | 0.001–0.05 s |
| `gate.hold` | `dynamics.gate.hold` | 0–0.5 s |
| `gate.release` | `dynamics.gate.release` | 0.02–1 s |
| `compressor.enabled` | `dynamics.compressor.enabled` | Off/on |
| `compressor.threshold` | `dynamics.compressor.threshold` | −60 to 0 dB |
| `compressor.ratio` | `dynamics.compressor.ratio` | 1–20 |
| `compressor.attack` | `dynamics.compressor.attack` | 0.001–0.1 s |
| `compressor.release` | `dynamics.compressor.release` | 0.03–1 s |
| `compressor.makeup` | `dynamics.compressor.makeup` | −12 to +18 dB |

The full map contains **64 parameters**: three globals, 25 per side, and 11 dynamics controls. This is the proposed released contract, not a claim that every parameter is implemented natively today. Preserve waveform enumeration ordering after release. The three mixing controls have distinct meanings: `synthOscMix` balances the two oscillators, `synthMix` balances source audio and the synthesized voice within one branch, and `morph` balances the complete A/B branch outputs. `pitchMix` independently balances dry and transposed guitar in the pitch pedal.

### State that is not a continuous automation lane

Store `presetA`/`presetB` model identities, the complete shared stage permutation, active tone metadata, user sound snapshots, and all five slot assignments in versioned project state. Persist the settings needed to reproduce assigned sounds so later library edits do not silently alter an old song. Editor finish/grid preferences can be separate presentation state. Do not put imported demo audio, camera frames, or permission grants in the plug-in state.

For the first AU, routing edits and complete sound recall are deliberate editor actions. Do not expose eight independent stage-position parameters that can temporarily form invalid permutations. Automatable slot/routing recall can follow once its discrete semantics, state snapshots, preallocated processing, and offline behavior are defined. **Morph automation does not depend on that feature.**

## 4. Automation, timing, and pitch tracking

UI drags must send a begin gesture, host-notifying value changes, and an end gesture. Host playback updates the same parameter and editor without echoing another user gesture. JUCE provides these APIs and parameter attachments. Preserve IDs and assign nonzero AU parameter `versionHint` values; new parameters in later releases need larger hints, and existing parameters must not be removed. JUCE documents an ordering-related Logic/GarageBand limitation that otherwise breaks saved automation. [4]

The expected Logic workflow is: insert the AU on a guitar track, press **A**, select the plug-in's **Morph** parameter, then draw points or record fader movement with Touch/Latch. Read mode replays the curve. [5]

Keep morph smoothing in the audio engine. Initially match the browser's one-pole time constant, including its response to repeated updates; a same-duration linear ramp is not identical. Sample-accurate automation support is a separate host/wrapper validation target, not a consequence of using smooth interpolation. Logic explicitly notes that not all AUs support sample-accurate parameter automation. [6]

Immediate performance changes remain the default. Opt-in next-bar recall uses host tempo, quarter-note position, meter, and transport state, not `AudioContext.currentTime`, browser timers, or a fixed four-beat assumption. A drawn continuous Morph curve must never be re-quantized to bars. Delay tempo sync remains independent; preserve the current manual-time fallback and 0.04–3 s synchronized-time bounds unless changed explicitly. Handle missing host tempo and stopped transport sensibly. [7]

The guitar synth is an **audio-input effect** that tracks a monophonic guitar signal and resynthesizes it with two oscillators following the same detected note. Each oscillator has its own waveform and octave; oscillator 2 adds fine detune. It does not require MIDI conversion. A MIDI instrument or guitar-to-MIDI output would be separate functionality; Apple's effect/instrument definitions support this distinction. [8]

The separate **Pitch / Octave pedal transposes the original guitar audio**, including chords, using `ratio = 2^((semitones + cents / 100) / 12)`. It is independent of the synth oscillators and does not need note detection. The browser now uses a streaming STFT phase vocoder with preallocated FFT/overlap-add buffers and frame-to-frame phase-derived frequencies. A rejected fixed-grain prototype produced incorrect sidebands on nonaligned notes and a 220/330 Hz chord; those cases are regression fixtures. Preserve dry transparency when neutral/disabled/zero mix. The processed signal has nominal buffering of 2048 frames at 48 kHz (42.7 ms); FFT size scales with sample rate. Transient smearing and spectral coloration remain quality limits, not a promise of commercial pitch-shifter equivalence.

The four-instance, independent-stereo Node fixture processed one second at 48 kHz in approximately 437 ms active versus 14 ms disabled on this executor, using 301,154 bytes of typed-array buffers per instance. Dormant/zero-mix/neutral pedals retain input history but skip FFT work; activation leaves dry audio audible while overlap-add fills, then fades to processed audio over 6 ms. Enabled queued banks prepare while muted. This is a bounded implementation check, not a mobile/browser real-time guarantee. Profile active A/B branches plus outgoing/queued banks on target devices. The browser's 42.7 ms spectral window is an explicit prototype tradeoff, not the chosen algorithm for a native live-mode target under 10 ms; faster C++ or Rust execution alone does not shorten that window.

Pitch tracking adds **acquisition/response time**, depending on note frequency, confidence, onset, and the analysis window. That is different from a fixed signal delay introduced by buffering, lookahead, or oversampling. Report measured, fixed processing delay to the host and align parallel/bypass paths where appropriate. Do not report the detector's variable acquisition time as a universal latency value, and do not claim host compensation makes live tracking instantaneous. Measure both independently. The default synth-before-pitch order keeps a low note within the tracker’s 65–1400 Hz range before transposition; the clean-reference route also supports a fully wet pitch-before-synth order. This is pitch-reference handling, not modulo arithmetic on waveform samples, and does not remove the pitch pedal's audible delay. Partial pitch blends or other reordered processing can still change tracking behavior.

Camera inference stays off the audio thread. A later native gesture integration should record resulting parameter automation; project playback and offline bounce must reproduce it with the camera disabled and editor closed. Recording a whole preset gesture must include all affected state, not only a transient slot label.

## 5. Implementation milestones and acceptance gates

### A. Select the live algorithm and establish a shared-core benchmark

Meet the live latency requirements in section 8 before adopting a pitch algorithm for the native product. Compile the same bounded DSP experiment natively and to WASM; record actual CPU cost, fixed delay, transient response, and pitch correctness on guitar fixtures. Keep the existing browser release as a reference and prototype, not as proof that its 42.7 ms pitch processor meets the live target.

### B. Prove AU and Morph in Logic

Build a small AUv2 processor with two persistent, distinguishable native audio chains, the same linear output mix, Morph smoothing, a minimal parameter-bound editor, and saved state. This is a proof of the host contract, not the completed sound port.

Accept only when:

1. AU validation and Logic's Plug-in Manager pass; mono input and the supported output layouts are declared and work.
2. Drawn 0→1→0 Morph automation changes the audible A/B blend and moves the editor fader. An identical A/B fixture stays level through the midpoint.
3. Touch/Latch records a drag and Read replays it without feedback or stuck gestures.
4. Closing the editor leaves audio and automation running; multiple instances remain independent.
5. Saving, closing, and reopening the Logic project restores settings; offline bounce reproduces the curve without browser, network, or camera dependencies.

### C. Port the complete sound engine

Implement the 64-parameter contract, native gate/pitch/synth and remaining stages, graph order, preset migration, and bounded bank transitions. Capture browser reference renders for clean, fuzz, ambience, two-oscillator synth, semitone/cents pitch changes, halfway blend, post-reverb gating, and routing changes. Compare level, spectral balance, envelopes, tails, and timing; use a numerical null comparison only where implementations actually match.

Test 44.1/48/96 kHz, changing/small/large buffer sizes, silence, abrupt automation, transport jumps, cycle playback, tempo/meter changes, bypass, and offline rendering. Exercise low guitar notes, high notes, bends, releases, noisy input, and chords; document the synth's monophonic limit. Test low E through both synth-before-pitch and fully wet pitch-before-synth, verify known pitch offsets are applied exactly once, and exercise transitions into partial pitch blends. Measure fixed latency separately from tracking acquisition and determine a suitable host tail-length declaration.

No allocation, locks, file/network access, camera inference, or editor work belongs in the render callback. Preallocate stage buffers and routing resources; complete preset preparation elsewhere and publish a bounded transition safely. JUCE state snapshots are thread-safe but use locks, so do not copy/replace the state tree from audio processing. [9][10]

### D. Editor, distribution, and optional VST3

Embed the polished editor and local assets, test offline and hidden-editor behavior, and profile several concurrent instances. Add optional native gesture control only after audio/automation reliability. Build on macOS with an appropriate Apple toolchain; support Apple silicon natively and a universal arm64/x86_64 binary if Intel compatibility is included. Validate in Logic itself. For distribution, prepare Developer ID signing/notarization and choose the appropriate JUCE licensing route. Add VST3 and test it in a VST3 host separately. [2][13][14][15]

**Current verification boundary:** browser/Node DSP and UI checks validate the playground, schema, and reference fixtures. They do not establish WASM speedup, sub-10-ms live behavior, AU loading, Logic automation recording, native render performance, macOS signing, or real guitar/interface round-trip latency. Those are explicit milestone gates, not completed work.

## 6. Optional blend modes: design exploration

Jesse proposed a Photoshop-like choice of blend behavior for the motorized fader. This is a proposed extension, not part of the current browser release or a requirement to rewrite existing saved tones.

- **Mix:** retain the current linear A/B output crossfade as the default and migration behavior.
- **Transform:** interpolate suitable continuous synthesis/effect parameters in their musical domains. Use logarithmic frequency mappings; define discrete waveform/routing changes separately. This is a distinct mode, not a silent replacement for current A/B processing.
- **Multiply:** ring-modulate the A/B waveforms, with a controllable amount of interaction near the slider center. For example, crossfade A → hybrid → B while retaining exact A and B endpoints. Bound gain and remove DC; raw multiplication creates sum/difference frequencies and changes level.
- **Difference:** subtract the signals to expose differences, acknowledging phase cancellation and potential silence for identical inputs.
- **Spectral morph:** later, analyze and combine spectral characteristics. This requires a separate DSP/latency design and should not be presented as an already implemented mode.

A released mode choice and interaction amount would need stable host parameters and project state. Add them with new parameter version hints; keep `morph` identity and legacy Mix behavior. First investigate Mix, Transform, and Multiply, using level-matched examples and testing their endpoint invariants. Alchemy’s crossfade/morph distinction and ring modulation are useful references. [16][17]

## 7. Sound reference: Audio Hertz Soklo GS-5

Jesse identified **Soklo GS-5 as the closest reference for recreating the guitar sound on his released Jesse From the Future music**. He did not use that plug-in on those recordings. Treat it as a useful sound-design reference, with his own recordings as the target; this is not a claim that the current playground sounds identical.

**Confirmed preference: Deep.** Focus the next comparison on a weighty low register, rounded onset, stable tracking, and playing dynamics. The current **Sub circuit** triangle/sine preset, with both oscillators one octave down, is the nearest starting point in our control set, not a verified GS-5 match. Preserve attack definition and level when evaluating how much dry guitar to blend back in.

The official product describes monophonic guitar resynthesis that follows bends and vibrato, five character engines (Deep, Vintage, Solo, Strings, Harmony), guitar/synth blending, and built-in distortion, modulation, bitcrushing, ring modulation, and gated reverb. That confirms that the current audio-driven synth plus effects direction is relevant. It does not establish the proprietary algorithms behind those engine names. [18]

| Area | Documented GS-5 behavior | Current playground and meaningful gap |
| --- | --- | --- |
| Voice design | Five named engines. [18] | Two adjustable oscillators with four waveforms, filter, attack/release, and glide. Bass/lead/pad presets are starting points, not equivalents of those five engines. |
| Harmony | Original voice plus two independent ±24-semitone voices. [19] | Two oscillators offer octave choices, with fine detune on oscillator 2. The pitch pedal transposes its whole input; it does not add independently tuned harmony voices. |
| Blending | Separate engine blend and global dry/processed mix. [19] | Synth mix is comparable in purpose. Main Morph instead mixes two complete processed branches; clean comparison is an on/off path, not a separate continuous global wet/dry control. |
| Stereo thickness | Two oppositely detuned extra voices create width. [19] | Oscillator 2 can detune, but the synth currently sends the same synthesized voice to both channels. Reverb width is a different mechanism. |
| Distortion | Four modes; Pre and Post can run together. [19] | One continuous soft-saturation stage per branch. It can move, but cannot appear both before and after ambience in the same branch. |
| Texture | Bit-depth/sample-rate reduction and frequency-controlled ring modulation. [19] | Neither dedicated effect exists yet. The proposed A/B Multiply blend would use a different modulation source. |
| Ambience | Timed nonlinear gated tails; successive tails overlap. [19] | A decaying convolution tail plus a movable noise gate. Gating the whole post-reverb signal is not the same as shaping only each reverb burst. |
| Routing | Only the bitcrush/ring-mod/reverb group reorders. [19] | All eight playground stages can move. Preserve that existing flexibility. |

**Recommended next sound-design investigation, after the current release:** first tune Sub circuit against the preferred Deep reference, prioritizing low-end balance, rounded attack, tracking reliability, and response to picking strength. Then test whether stereo detuning, contrasting saturation, and timed gated ambience improve Jesse's specific sound. Bitcrush, dedicated ring modulation, and semitone harmony remain later options. These are proposed experiments, not additional features implemented by this update. Keep the existing 64-parameter contract as the current inventory; version any later additions.

Use the same dry guitar phrase for comparisons, keep monitoring levels matched, and change one module at a time. Prioritize response to picking strength, bends, note endings, sustained width, and the shape of ambience. Ask for a preferred GS-5 setting or a short dry/processed reference when moving from architecture research to a specific tone match. Documentation alone cannot determine which combination recreates his sound.

The manual quotes approximately 12 ms note detection. This is a vendor claim, not a measurement of our implementation or complete monitoring latency. [19] This comparison is based on the official page, manual, and current source inspection; no plug-in installation, listening comparison, or sonic matching was performed.

## 8. Native live mode: under 10 ms

The complete live DSP path should add **less than 10 ms**, including oversampling, lookahead, and alignment between parallel branches. Use a working algorithm budget of approximately 6–8 ms so the wrapper and other stages have room. At 48 kHz, 10 ms is 480 samples. This is a design and acceptance target, not an achieved result.

### Keep three measurements separate

| Measurement | Definition and acceptance |
| --- | --- |
| Fixed processing latency | Delay from the complete DSP path; measure and declare it accurately to the host. Live target: under 10 ms for every supported live route. |
| Synth tracking response | Time from a new note, bend, or legato change to the correct synthesized pitch and envelope. Report distributions by register and technique, including octave errors. |
| Physical monitoring round trip | Interface conversion, driver/buffers, Logic, the plug-in, and output conversion. Measure with physical loopback on the actual Mac/interface, alongside a baseline without the plug-in. |

An immediate dry attack or a zero latency declaration does not prove that the synthesized note responded within 10 ms. The current tracker acquires controlled first notes around 37–41 ms, with frequency/confidence/glide-dependent transitions. Low E's 82.4 Hz fundamental has a period of about 12.1 ms. Inferring its pitch before a full cycle is not universally impossible, but harmonic-rich attacks and arbitrary fresh notes make a reliable sub-10-ms response difficult. Assess early predictions and confirmed notes separately.

Apple defines AU latency as signal-processing delay and recommends keeping it fixed rather than changing it with controls or bypass. The native implementation should align the parallel and bypass paths to a stable reported delay, using the host latency API. Intentional musical delay and reverb tails are separate. [24]

### Choose algorithms before committing to a port

Start with the oscillator/filter/gate/drive/mix path and measure the compressor and oversampling choices. Do not add lookahead or accumulate a complete host block merely for implementation convenience. The current 42.7 ms pitch processor remains a browser reference and potential slower quality-mode comparison; translating it into C++ or WASM cannot make that window shorter.

For the pitch pedal, benchmark **Signalsmith Compose** as one candidate: its vendor advertises fixed 5–10 ms typical configurations, complex-chord processing, a C++11 implementation, and a web demo. Verify those claims with our own fixtures and assess licensing before adopting it. Select a configuration below the chain's overall limit, not one that consumes the entire 10 ms budget alone. Compare it with a smaller-window native prototype; shrinking an FFT alone is not proof of acceptable bass tuning or transient quality. No library has been acquired or selected. [23]

For guitar-to-synth tracking, compare an incremental version of the current detector with a predictor-and-confirmation approach. Cycfi Q's BACF detector exposes a lower-confidence early prediction and a confirmed estimate, making it a useful research candidate. That API does not establish sub-10-ms tracking on every guitar note. Preserve the clean reference and known-offset path for pitch-before-synth, and consider direct waveform-based synthesis as a separate sound mode if it better meets the response requirement. [26]

### Acceptance measurements

Test native and WASM builds at 44.1, 48, and 96 kHz, including 32-, 64-, and 128-sample host blocks and the browser's actual render quantum. A 64-sample block at 48 kHz gives about 1.33 ms of wall-clock time to finish; the signal-delay target is not permission to spend 10 ms inside each callback. Profile under automation, editor animation, and several instances. A proposed initial headroom goal is a 99.9th-percentile callback cost below half the host deadline on the reference Mac, with no observed underruns in a sustained run. Apple documents render deadlines, allocations, and blocking locks as concrete causes of glitches. [25]

Retain the existing controlled pitch criteria: single-tone error within 5 cents, independent chord components within 10 cents, amplitude and stereo-isolation checks, and notes that do not align conveniently with analysis bins. Add real clean DI guitar: low E, staccato, soft notes, hammer-ons, bends, releases, and noisy attacks. Report onset/transition latency and false-note/octave errors separately from steady-state pitch accuracy. Do not market a zero-buffering processor with delayed note acquisition as a sub-10-ms guitar synth.

The browser adds its own audio-device and scheduling constraints. A WASM speedup is useful only if measured for the complete worklet, including transfers; it does not guarantee a sub-10-ms input-to-speaker browser round trip. No native or WASM implementation or live-latency result is delivered in this update.

## Sources

1. [Apple: Work with Audio Units in Logic Pro](https://support.apple.com/en-by/guide/logicpro/lgcp22a0dab0/12.3/mac/15.6)
2. [JUCE: supported formats and capabilities](https://juce.com/features/)
3. [JUCE: WebView overview](https://juce.com/blog/juce-8-feature-overview-webview-uis/) and [WebSliderParameterAttachment](https://docs.juce.com/master/classjuce_1_1WebSliderParameterAttachment.html)
4. [JUCE: AudioProcessorParameter, gestures and AU version hints](https://docs.juce.com/master/classjuce_1_1AudioProcessorParameter.html)
5. [Apple: automation parameter selection](https://support.apple.com/en-ke/guide/logicpro/lgcp00e320cb/mac) and [automation modes](https://support.apple.com/guide/logicpro/choose-automation-modes-lgcpb1a6ab26/12.3/mac/15.6)
6. [Apple: General Audio settings and sample-accurate automation](https://support.apple.com/en-vn/guide/logicpro/lgcp0ed343a9/mac)
7. [JUCE: AudioPlayHead::PositionInfo](https://docs.juce.com/master/classjuce_1_1AudioPlayHead_1_1PositionInfo.html)
8. [Apple: creating an Audio Unit extension, effect and instrument types](https://developer.apple.com/documentation/avfaudio/creating-an-audio-unit-extension)
9. [Apple: creating custom audio effects and real-time constraints](https://developer.apple.com/documentation/avfaudio/creating-custom-audio-effects)
10. [JUCE: AudioProcessorValueTreeState](https://docs.juce.com/master/classjuce_1_1AudioProcessorValueTreeState.html) and [AudioProcessor](https://docs.juce.com/master/classjuce_1_1AudioProcessor.html)
11. [iPlug2: native and Web Audio Module targets](https://iplug2.github.io/)
12. [Faust: native and WebAssembly DSP compilation](https://faustdoc.grame.fr/manual/introduction/)
13. [Apple: porting audio code to Apple silicon](https://developer.apple.com/documentation/apple-silicon/porting-your-audio-code-to-apple-silicon)
14. [Apple: notarizing macOS software](https://developer.apple.com/documentation/security/notarizing-macos-software-before-distribution) and [Logic Plug-in Manager validation](https://support.apple.com/en-in/guide/logicpro/lgcp9e26ef17/10.7/mac/11.0)
15. [JUCE: current licensing FAQ](https://juce.com/get-juce/)

16. [Apple: Alchemy morph controls](https://support.apple.com/en-ge/guide/logicpro/lgsib359659f/mac)
17. [Cycling ’74: tremolo and ring modulation](https://docs.cycling74.com/learn/articles/06_synthesischapter02/)
18. [Audio Hertz: Soklo GS-5 official product page](https://audiohertz.com/product/soklo-gs-5/)
19. [Audio Hertz: Soklo GS-5 user manual v1.1, especially controls and routing](https://audiohertz.com/manual-files/Audio-Hertz_Soklo-GS-5-Manual.pdf)
20. [Emscripten: Wasm Audio Worklets API](https://emscripten.org/docs/api_reference/wasm_audio_worklets.html)
21. [Chrome for Developers: Audio worklet design pattern](https://developer.chrome.com/blog/audio-worklet-design-pattern)
22. [Rust: wasm32-unknown-unknown compilation target](https://doc.rust-lang.org/rustc/platform-support/wasm32-unknown-unknown.html)
23. [Signalsmith Compose: low-latency pitch shifting](https://compose.signalsmith-audio.co.uk/)
24. [Apple: AU processing latency](https://developer.apple.com/documentation/audiotoolbox/auaudiounit/latency.md)
25. [Apple: analyzing audio performance with Instruments](https://developer.apple.com/documentation/audiotoolbox/analyzing-audio-performance-with-instruments.md)
26. [Cycfi Q: BACF pitch detector and early prediction](https://cycfi.github.io/q/q/v1.6/reference/pitch/bacf_pitch_detector.html)
