# Vocal Playground Studio — browser alpha

Open `/amps/vocals/` on the deployed site, or run `npm run serve` and open
`http://127.0.0.1:8768/amps/vocals/`.

Load a dry mono or stereo vocal, choose a sound, set the song key/allowed notes,
and play or export the result. The included eight-second synthetic vowel study
is an original generated test signal, not a recorded singer or a quality demo.
The browser never uploads selected audio. Only knob/key settings are saved in
localStorage. No microphone, account, API, or paid service is needed.

## Scope

- Five starting presets matching the native Vocal Playground Studio controls.
- Pitch correction amount and retune speed, key/scale and a custom note mask.
- Two oscillators with Soft/Reed/Glass/Deep characters, synth/voice blend,
  brightness, octave and output level.
- Input/target note display, waveform, seek, loop and original comparison.
- Local 16-bit PCM WAV export, with clipping detection before download.
- Up to 180 seconds and 64 MiB per import. Codec support follows the browser's
  `decodeAudioData`; WAV is the most portable choice. Decoding resamples to the
  48 kHz studio context. Export retains that rate, channel count and decoded
  duration; it does not preserve compressed-file metadata or an embedded DAW
  timestamp. Place it at the same timeline start as the imported clip.

This is a studio workflow: changing a sound renders a replacement in a module
Web Worker, while the UI and the previous render remain available. Versioned
messages reject obsolete results, including when another file is imported.
The worker yields periodically so cancellation can be delivered. Playback
crossfades between renders/original at the current timeline position.

## Audio path

The existing browser pitch and synth engines are reused. Their new constructor
options are opt-in: `new PitchShifter(sampleRate, { alignDry: true })` aligns bypass audio with
the spectral output; `new GuitarSynth(sampleRate, { vocal: true })` requires a more periodic
signal and releases invalid note tracking sooner. A per-sample correction
ratio steers the synth's clean input reference. Existing guitar defaults stay
unchanged.

The renderer delays the synth by the same FFT latency as the pitch stage,
flushes the buffered samples and trims that fixed delay. There is no added
leading silence or change to the sample count. Analysis still needs time to
acquire a note at an onset. Synth release outside the source duration is
trimmed; leave silence at the end of a source if you want that tail retained.

The browser JS and native C++ engines are separate implementations with matched
controls, not bit-identical audio. Formants are not preserved. Large tuning
shifts can change vowel timbre; consonants and expressive/noisy singing still
need listening evaluation on real recordings. Use one dry voice, not a full
mix, harmonies, or reverb-heavy stems. This alpha does not offer live mic
monitoring or commercial Auto-Tune software.

## Verification

`npm run test:vocals` covers pitch convergence, synth octave/retuning, noise
release, dry stereo alignment at 44.1/48/96 kHz, key-preserving presets, custom
notes, sample-accurate duration, PCM layout, clipping indication, cancellation
and replacement of an in-flight worker source. `npm run test:amp` covers the
shared guitar engines and their existing browser integration.

For UI checks, load the test phrase; play, compare, seek, loop, switch presets,
edit notes while rendering, then download. Re-import that WAV to exercise the
file decoder. Check an unsupported file, keyboard controls and a narrow screen.
