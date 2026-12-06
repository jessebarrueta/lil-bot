# Vocal Playground Studio

**0.1.0-alpha.1 · development build**

A small native vocal effect from Enormous Brain: pitch correction and a
two-oscillator synth driven by one singer's pitch and amplitude. Start with
a sound, choose the song's key/scale, then adjust Tune intensity, Retune speed,
and Voice / synth. This is the studio-first sibling of Amp Playground.

![Vocal Playground Studio](docs/Vocal_Playground_Studio.png)

The AU appears under **Audio Units → Enormous Brain → Vocal Playground Studio**
in Logic. Insert it on an audio track containing a dry vocal recording.
This is an audio effect, not a MIDI instrument or voice-cloning model.

## Five starting sounds

| Sound | Starting point |
| --- | --- |
| Soft focus | Partial, slower correction with the original voice in front |
| Hard line | Fast, full correction for stepped notes |
| Velvet circuit | A soft synth blended under the tuned voice |
| Neon lead | Bright synth, tight tuning, mostly synthetic output |
| Low orbit | Rounded synth one octave below the voice |

Factory selection changes the nine tone controls only. **Song key, scale,
custom notes, original comparison, and output gain remain unchanged.** Edits
show “Custom sound”; selecting a factory sound again resets its tone controls.
Use the DAW's preset facilities to save your own sounds. Complete settings
are also saved in the DAW session. Schema 2 appends the two envelope parameters
without changing existing parameter IDs/order. Schema 1 sessions migrate their
old amount to one quarter and retain the original 0 ms hold / 45 ms release.

## Controls and voice behavior

- **Tune intensity:** 0–25% covers the previous 0–100% depth range. Above 25%,
  retuning becomes faster and note locking firmer. At 100%, response is fixed
  at 0.5 ms; this is a control time constant, not total tracking latency.
- **Retune speed:** 5–300 ms base response, shortened by intensity above 25%.
  Disabled at 100% intensity because hard lock fixes the effective response.
- **Key / scale:** Chromatic, Major, Minor, Major/Minor pentatonic, or Custom.
  Toggling a keyboard key copies the active scale into Custom before editing
  it. All notes may be excluded; this turns correction off but keeps synthesis
  available. A blue input circle and orange target diamond show what the detector hears.
- **Voice / synth:** linear blend from corrected voice to generated synth.
  The same corrected audio feeds the voice and the synth detector, with no
  parallel original layer. At 100%, words are replaced by oscillator tones;
  it is not a vocoder.
- **Character, Brightness, Synth octave:** compact control of the two oscillators.
  Octave affects only synthesis. The voice branch preserves unvoiced consonants.
- **Note hold / Release:** sustain the last confident note for 0–1,000 ms through
  tracking gaps, then fade with a 20–1,200 ms exponential time constant. A long
  release can remain audible beyond that time. The host tail includes this decay.
- **Hear original:** unity-gain, latency-aligned original audio. Host bypass
  has the same behavior. Both remain aligned while changing settings.

The voice path does not include the guitar amp's filters, input trim,
saturation, gate, compressor, echo, reverb, A/B morphing, or camera companion.
Only the underlying pitch and oscillator DSP is shared. It has its own AU
subtype `VcSt`, VST3 ID, bundle ID, and session schema, so it can coexist with
both Amp Playground products. Guitar parameter IDs and behavior stay intact.

## Studio scope and current limits

Use a **single dry singer**, not a choir, chord, backing track, or already
reverberant mix. The current detector covers approximately 65–1400 Hz and
requires a periodic segment before committing to a note. Natural pitch slides,
vibrato, fry, breathiness, and noisy recordings need listening evaluation.

The fixed delay reported to the DAW is **2,048 samples** at 44.1/48 kHz
(46.44/42.67 ms), and **4,096 samples** at 96 kHz (42.67 ms). Dry, tuned voice,
synth, and bypass share this alignment. Pitch observation, retune behavior,
and the synth envelope take additional response time; that response is not
a second fixed delay and is not claimed as compensated away.

The alpha reuses the spectral pitch shifter from Amp Playground. It does
**not yet preserve formants**, so shifting pitch can alter vowel colour;
transients can smear and rapid correction may sound synthetic. The presets
are creative starting points, not reproductions of named singers. Doubling,
harmonies, compression, de-essing, ambience, and a Live edition are later work.
Automated harmonic/noise fixtures do not establish quality on real voices.

## Build

Use the same pinned JUCE 9.0.6 dependency and C++17 toolchain as Amp Playground.
The vocal target needs no Node, browser runtime, camera assets, or network
service at runtime. From the repository root:

```sh
cmake -S native/vocal-playground -B build/vocal -DCMAKE_BUILD_TYPE=Release
cmake --build build/vocal --config Release --parallel 3
ctest --test-dir build/vocal -C Release --output-on-failure
```

On macOS append `'-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64'` and
`-DCMAKE_OSX_DEPLOYMENT_TARGET=11.0` to configure. Outputs are under
`build/vocal/VocalPlaygroundStudio_artefacts/Release/{AU,VST3}`.
On Linux install JUCE's X11/font development dependencies; run desktop tests
under Xvfb. Add `-DVOCAL_BUILD_EDITOR_TESTS=ON` for the real editor suite and
its rendered screenshot. Set `-DVOCAL_BUILD_PLUGIN=OFF` for dependency-free
DSP tests, or `-DAMP_JUCE_SOURCE_DIR=/path/to/pinned/JUCE` to reuse a checkout.

```sh
python3 native/vocal-playground/scripts/package.py build/vocal --output packages
```

CI creates development packages for macOS AU/VST3, Windows VST3, and Linux
VST3. macOS development bundles are ad-hoc sealed for integrity. **These are
not Developer ID signed/notarized public downloads.** The existing Amp
Playground public release/signing pipeline is not changed. Complete the vocal
signing/notarization and Logic listening checks before sending a Mac installer
to testers; do not work around Gatekeeper by disabling security settings.

## Verification

Tests cover scale mapping, harmonic pitch convergence at 44.1/48/96 kHz,
unvoiced rejection, hold/release envelopes, original consonant preservation, block-size independence,
reset, nonfinite input, audio-thread allocations, mono/stereo layouts, host
bypass, session restore, malformed-state rejection, and actual editor controls.
The existing Amp core suite is also run whenever this shared DSP changes.
CI additionally validates the AU and Linux VST3. Check the run for actual
platform results; a workflow definition alone is not validation evidence.
