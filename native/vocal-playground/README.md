# Vocal Playground Studio

**0.2.0-alpha.1 · Studio audio effect**

## Install in Logic

Quit Logic. In Finder press Command-Shift-G and open
`~/Library/Audio/Plug-Ins/Components/`. Create the folder if needed.
Copy **Vocal Playground Studio.component** from the AU folder there.
Reopen Logic and insert **Audio FX → Audio Units → Enormous Brain → Vocal Playground Studio**
on a single recorded vocal. No MIDI track, sidechain or web connection is needed.

## Make the vocal sing a chord

1. Select **Vocoder / Follow voice** to hear the robot track your tuned melody.
   At 100% blend you hear the vocoder alone. Reduce the blend to bring back
   the pitch-corrected lead. Raise Consonants for clearer S and T sounds.
2. Click **Piano roll**. During playback click **Playhead** to jump to the
   current page, or enter the first beat directly. Beats are quarter notes
   from project start. In 4/4, bar 9 starts at beat 33.
3. **Add chord** puts C major across the visible page. Alternatively drag
   to draw, move or resize notes. Right-click a note to delete it.
   The grid supports eight simultaneous notes and 2,048 notes per instance.
   Rests silence the vocoder. The lead keeps its own pitch.
4. **Trace take** monitors the robot in Follow voice mode during playback with the editor open. Stop Logic or
   click **Finish trace** to replace the roll with approximate melody notes.
   **Import JSON** replaces it with browser-saved notes, beginning at the
   displayed first beat. Seconds convert to beats using the last reported
   tempo. Play Logic briefly first and check the BPM. Use Undo to revert.
5. Blend in the lead beneath the grid. **Follow** pages with playback.
   Logic saves the roll and controls with the session. Notes stay at absolute
   project beats even when you move an audio region.

Pitch target can follow continuously, anchor to the early voiced pitch, or
anchor while allowing stable runs. Opening window sets the capture duration.
This detects voiced phrases. It does not parse lyrics. Strict anchoring can
flatten intentional changes on a connected phrase.

## Five starting sounds

| Sound | Starting point |
| --- | --- |
| Soft focus | Partial, slower correction with the original voice in front |
| Hard line | Fast, full correction for stepped notes |
| Velvet circuit | A soft synth blended under the tuned voice |
| Neon lead | Bright synth, tight tuning, mostly synthetic output |
| Low orbit | Rounded synth one octave below the voice |

Factory selection returns to Synth and changes the nine tone controls. **Song key, scale,
custom notes, original comparison, and output gain remain unchanged.** Edits
show “Custom sound”; selecting a factory sound again resets its tone controls.
Use the DAW's preset facilities to save your own sounds. Complete settings
are also saved in the DAW session. Schema 3 adds the roll, layer and anchoring. Schema 2 appends the two envelope parameters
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

The fixed delay reported to the DAW is **4,096 samples** at 44.1/48 kHz
(92.88/85.33 ms), and **8,192 samples** at 96 kHz (85.33 ms). Dry, tuned voice,
synth, and bypass share this alignment. Pitch observation, retune behavior,
and the synth envelope take additional response time; that response is not
a second fixed delay and is not claimed as compensated away.

The alpha reuses the spectral pitch shifter from Amp Playground. It does
**not yet preserve formants**, so shifting pitch can alter vowel colour;
transients can smear and rapid correction may sound synthetic. The presets
are creative starting points, not reproductions of named singers. Doubling,
compression, de-essing, ambience, and a Live edition are later work.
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

Only Mac packages labeled signed have passed Developer ID, notarization and
stapling checks. Other CI packages are development builds. Keep macOS security
settings enabled. Use this version for playback and mixing with delay compensation.

## Verification

Tests cover scale mapping, harmonic pitch convergence at 44.1/48/96 kHz,
unvoiced rejection, hold/release envelopes, original consonant preservation, block-size independence,
reset, nonfinite input, audio-thread allocations, mono/stereo layouts, host
bypass, session restore, malformed-state rejection, and actual editor controls.
The existing Amp core suite is also run whenever this shared DSP changes.
CI additionally validates the AU and Linux VST3. Check the run for actual
platform results; a workflow definition alone is not validation evidence.
