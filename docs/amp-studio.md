# Amp Playground

The concept collection lives at `/amps/` within Lil Bot's deployment, publicly routed through `enormousbrain.com/lil-bot/amps/`. It uses Jesse's supplied QUAD / DUO / SUB concept visualization. Its playable companion is `/amps/playground/`, publicly routed through `enormousbrain.com/lil-bot/amps/playground/`. There are no amp sales or hardware-performance claims.

## Current playable version

The playground uses Robot Studio's cream, charcoal, and orange palette and direct controls. QUAD is a procedural Three.js model with four ribbed grilles, an orange handle, a working morph carriage and volume dial, and NOW/NEXT displays. It supports cream, ink, and sage finishes, orbit/front/back views, and a visible floor grid. A Canvas2D illustration and the complete HTML control surface remain usable when WebGL2 is unavailable.

1. **Play a riff.** Explicit Play resumes a single AudioContext. The original synthesized Workshop riff is four bars at 92 BPM and is clearly labeled as a demo, not a Jesse recording. Pause preserves loop position. Hiding/leaving the page pauses audio. Sound never autoplays.
2. **Find a tone.** Tone A and Tone B each select Glass, Warm room, Velvet fuzz, or Orbit. Each path includes drive, low-pass tone shaping, a filtered dotted-eighth delay and convolution reverb. The orange slider performs a smoothed linear crossfade; clean comparison preserves position. The Dynamics tab controls a stereo-linked envelope noise gate followed by a compressor before the A/B split. Both have independent on/off switches. Gate settings include threshold, attack, hold, and release; compression settings include threshold, ratio, attack, release, and makeup gain. The gate operates before delay/reverb, allowing effect tails to fade after the input closes. A bounded final shaper guards output peaks. The physical knob controls master volume.
3. **Build a library; fill five slots.** A sound stores both effect chains, the A/B blend, and a complete compressor/gate snapshot. Legacy saves without dynamics migrate safely to defaults. Eight factory sounds start the library; users can name and save additional sounds locally. The five performance slots store references to library sounds and can be reassigned independently. The library is not limited to five sounds. Factory slots start with Warm room, Velvet fuzz, Orbit, Fuzz in space, and Glass house. Resetting slots preserves saved library sounds.
4. **Cue changes.** Buttons or keys 1–5 recall the sound assigned to each performance slot. While playing with a known BPM, both complete effect chains, their blend, compressor/gate parameters, and any exit from dry bypass are scheduled for the next four-beat bar using audio automation. NOW/NEXT shows the actual and pending sounds. A newer cue replaces an older one. Moving the slider, changing either effect or a dynamics setting, pausing, or bypassing cancels a pending cue. A closed fist or key 0 bypasses all effects immediately with a 12 ms anti-click ramp and cancels queued automation; the loop continues at its current position. Dry bypass also skips the gate and compression, retaining master volume and final peak protection. Space plays/pauses, C toggles clean comparison, and Escape cancels a cue. Keyboard shortcuts do not intercept text/select fields.
5. **Bring a loop.** Local audio is decoded on the device and never uploaded. The entire file loops, so import a prepared seamless stem that starts on beat one. Maximum 30 MB and two minutes. Tempo starts unknown: cues apply immediately until a BPM of 40–240 is set. BPM changes sync/echo timing, not playback speed. The local file and its metadata are not persisted.
6. **Try gestures.** Camera is opt-in and requests video only. One to five extended fingers, including the thumb, select the assigned performance slot after a 520 ms stable hold. A confidently closed fist held for 650 ms bypasses effects; no hand or an uncertain/clipped hand is never treated as a fist. Different stable gestures can follow directly, while an unchanged pose fires once; lowering the hand for 240 ms rearms it. Inference is limited to 12.5 fps. Camera tracks and model resources stop on disable, errors, backgrounding, and navigation; canceled permission requests cannot restart them later. Frames are processed locally with no recording or uploads. WebGL is checked before loading model assets or requesting the camera. Touch and keyboard controls remain available if camera access/model loading fails.
7. **Find the song, when stems arrive.** The song link is hidden for the synthesized demo and local files. Only an actual supplied Spotify track URL becomes an outbound full-song link. No streaming audio is used as the demo source.

The amp, playback controls, and tabs remain visible on phones; the selected settings panel scrolls independently. In landscape, the amp/player occupy the left and settings the right. Tone, dynamics, preset library, five slot assignments, volume, finish, and grid settings are remembered locally; playback and camera permission are never automatically resumed. Saved tones do not include imported audio, camera data, or master volume.

## Source and verification

- `dist/amps/playground/index.html`, `style.css`, `app.js`: responsive controls, accessible tabs, and orchestration.
- `audio.js`: synthesis, effect graph, transport, file decoding, and scheduled cues.
- `dynamics.js`: normalized settings and safe defaults; `gate-worklet.js` and `gate-dsp.js`: audio-thread envelope follower, hysteresis, hold, and smooth gain transitions.
- `scene.js`: procedural QUAD, direct manipulation, and Canvas2D fallback.
- `camera.js`: lazy MediaPipe loading, hand classification, and permission/lifecycle handling.
- `presets.js`: factory library, validation, safe persistence, and independent five-slot assignment.
- `dist/vendor/mediapipe/`: pinned `@mediapipe/tasks-vision` 1.2.3, WASM, HandLandmarker Full model, checksums, notices, and Apache-2.0 license. Approximately 23 MB of optional assets are loaded only on camera enable.
- `scripts/vendor-camera.mjs`: reproducible vendoring, exact package-version and model-digest checks.
- `scripts/amp-audio.test.mjs`: synthesis, headroom, bar timing, queued automation, pause/resume, and cancellation regressions.
- `scripts/amp-dynamics.test.mjs`: sample-level gate noise suppression, attack/hold/release, hysteresis, stereo linking, disabled transparency, and finite output.
- `scripts/amp-presets.test.mjs`: libraries larger than five, complete dynamics persistence, legacy migration, preserved assignments, corrupt-storage recovery, and tone-only serialization.
- `scripts/amp-camera.test.mjs`: five finger counts, explicit fist versus absent/uncertain hands, hold timing, compatibility checks, and resource/cancellation behavior using synthetic landmarks and media fixtures.

Run `npm run test:amp` for audio, dynamics, preset, and gesture regression checks. Use `npm run vendor:camera` after `npm ci` to rebuild camera assets. The static app requires no API keys or backend. The large camera WASM is tracked losslessly compressed in `vendor-cache/mediapipe/`; `npm run prepare:amp` restores it to its original runtime URL after checking the pinned byte length and SHA-256. The helper uses only Node built-ins. Vercel and `npm run serve` run this preparation automatically; run it once before any other static preview server on a fresh checkout. Existing Vercel configuration serves the same-origin dependencies under the established `/lil-bot/*` rewrite.

### Verification in the first build

Browser checks covered playback/pause, queued sound changes, immediate dry bypass, library save/load and five-slot assignment including custom names surviving reload. Layout was inspected at 390×844, 320×568, 844×390, and desktop size. The 320px view has no horizontal page overflow and keeps the ground-grid control inside the stage.

All 42 automated audio, dynamics, preset, and camera checks pass. OfflineAudioContext rendered the actual production graph in ten cases: A, B, halfway, dry bypass, a generated local WAV, an intentionally overrange input, quiet noise with the gate enabled/disabled, and loud/quiet steps with the compressor enabled/disabled. All cases remained finite and bounded; only deliberately gated noise was silent. The real AudioWorklet suppressed the quiet test signal by more than 60 dB, and compression reduced the loud/quiet RMS ratio from 25.31 to 3.91. The overrange case peaked below 0.37 at maximum volume. A/B/halfway/clean differed, and the local WAV decoder kept playback stopped and BPM unknown until explicitly set. Browser checks also verified real worklet playback, changed gate/ratio settings surviving reload, and complete dynamics recall through slot 5. The five-tab Dynamics layout fits a 320px phone without horizontal overflow.

The cloud test browser cannot create WebGL contexts. The illustrated fallback was visually and interactively verified, and numerical checks keep all three 3D views within the camera frustum across six aspect ratios. Vendored camera assets resolve, but the MediaPipe pipeline also needs WebGL for image processing even with its CPU delegate. The app now detects that before downloads/permission. Actual WebGL rendering and real hand recognition still need a supported device check; no real camera was opened during development.

## Adding Jesse's recorded music

- One dry guitar stem Jesse is comfortable publishing on the open web, including permission for any collaborators' contributions.
- Exact loop start/end, sample rate, BPM and time signature; a short lossless source can be converted into web delivery formats.
- The song title, artist credit, and Spotify track URL. Do not invent these or use streaming-platform audio as demo source material.
- Decide whether the whole file is already a seamless loop or add explicit loop points to the audio loader.

The synthesized demo lets the controls ship before those recordings are provided. Do not substitute invented song credits, Spotify links, or unapproved public stems. Later possibilities: a recorded-stem picker, saved/shared tones, and DUO/SUB models. No storefront or pricing is implied by the concept page.

## Guitar synth direction

Jesse described the future product as a guitar synth: transform an incoming guitar signal into synth textures, keep a larger sound library, and load any five presets into a gesture-controlled performance bank. A polished pedal/plugin interface and DAW automation are potential extensions. This browser build currently processes a loop with effects and dynamics. It does not yet provide live guitar input, pitch tracking, a guitar-to-synth engine, or an installable VST/AU.
