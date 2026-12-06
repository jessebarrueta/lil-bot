# Vocal Playground Studio — browser alpha

Open `/amps/vocals/` on the deployed site, or run `npm run serve` and open
`http://127.0.0.1:8768/amps/vocals/`.

Load a dry mono or stereo vocal, choose a sound, set the song key/allowed notes,
and play or export the result. The featured demo is a 30-second, single-voice dry excerpt of “The First Part”
by Jesse from the Future, published with the artist’s permission. Its album-art
card links to the released song on Spotify. The demo loads only when selected;
playback never starts automatically. The synthetic vowel fixture remains in
tests only.
The browser never uploads locally selected audio. Only knob/key settings are saved in
localStorage. No microphone, account, API, or paid service is needed.

## Scope

- Five starting presets matching the native Vocal Playground Studio controls.
- Tune intensity: 0–25% spans the old 0–100% correction depth; 25–100% adds
  faster retuning and a firmer note lock. At 100%, the control response is
  0.5 ms (not the total analysis/render latency). Key/scale and custom notes remain available.
- Browser pitch target modes: Follow pitch (the existing behavior), Anchor early
  note, and Anchor + allow runs. An adjustable Opening window (40–300 ms,
  initially 100 ms) selects a target from the median opening voiced pitch.
  Anchoring settings survive preset changes and default off for saved sounds.
- Two oscillators with Soft/Reed/Glass/Deep characters, synth/voice blend,
  brightness, octave, Note hold (0–1,000 ms), Release (20–1,200 ms) and output level.
- Input/target note display, waveform, seek, loop and original comparison.
- Space toggles play/pause, including after moving sliders or choosing presets.
  Text fields, selects, checkboxes, note keys, links and modified shortcuts retain their normal keyboard behavior.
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

## Vocoder and piano roll (browser)

Turn on Vocoder in Synth. If blend was zero it jumps to 100% so you can
hear the effect. Blend mixes the tuned voice with the vocoder. At 100%
there's no parallel dry voice. Consonant clarity adds resynthesized treble
noise on bright consonants. The vocoder has a dedicated harmonic carrier
and follows the vocal envelope. Character, brightness and the plain synth
hold/release are inactive. Factory presets return to the plain synth.

Tuned voice uses pitch measured from the corrected audio, with the optional
synth octave shift. Piano roll uses the written pitches exactly, including
chords outside the scale. The key and anchor still affect the sung voice
that shapes the vocoder. Without roll notes the vocoder rests. The wet
branch is mono, using the stronger vocal channel, and the voice blend
retains the original channel layout.

Trace melody estimates notes using the current correction targets or, with
tuning bypassed, rounded input pitches. It skips brief detections and
extends notes slightly to cover consonants. Edit the result or draw notes
from scratch. Try a chord writes a sustained C major triad as an example,
without inferring a song key. The waveform ruler is in seconds. Tempo and
snap affect grid editing only. Numeric entry permits off-grid placement.
Up to eight simultaneous pitches, C2–C6, 2,048 notes per take.

Save notes and Open notes exchange a local JSON score in seconds. Notes
stay with the open take across preset changes but are cleared on reload or
replacement. Audio and scores are processed locally. WAV export includes
the selected mix. No live MIDI input or native vocoder in this version.

## Plain synth audio path

One corrected audio buffer feeds both the audible voice and the synth detector:
`input → pitch correction → { tuned voice, synth(tuned voice) } → blend → output`.
At 0% Synth blend you hear the corrected voice; at 100% you hear only synth.
There is no parallel original-voice layer. “Hear original” is a separate bypass.
Unvoiced consonants pass through the correction stage, and disabling Tune or
all allowed notes bypasses correction before both branches.

The shared pitch/synth engines use opt-in vocal settings; guitar defaults stay
unchanged. `alignDry` retains one fixed pitch-stage buffer even during bypass.
The renderer flushes and trims that buffer, preserving the original sample
count. The synth follows the corrected audio directly, with its own note
acquisition response rather than an additional fixed delay.

Note hold sustains the last confident note through gaps before Release begins.
Release is an exponential decay time constant, so its audible tail can extend
beyond the displayed value. Neither control invents notes before detection.
Tuning at high intensity also holds correction briefly through detector gaps.
Synth release outside the source duration is trimmed; leave silence at the end
of the source if you want the full tail retained.

## Anchoring a drifting vocal

In Tune, select **Pitch target → Anchor early note** and start with the 100 ms
Opening window. The input detector continues following the actual vocal, but
the correction destination stays on the opening note. This corrects a falling
or rising tail instead of snapping that tail to another scale note; the synth
receives that same corrected voice. Shorten the window if your scoop happens
early; lengthen it if the initial pitch is unstable.

This is sound-based phrase detection, not recognition of words or their literal
first half. A 60 ms unvoiced detector gap reacquires the next opening; shorter
dropouts retain the anchor. A jump more than six semitones from the target
reacquires too, keeping correction within the existing shifter range. Connected
syllables without a break can share one anchor. **Anchor + allow runs** accepts
a new note after about 180 ms of stable pitch, unless it is a quiet tail.
Intent cannot be inferred perfectly: strict anchoring can flatten intended
melody changes, while runs mode may follow a long, steady unintended slide.
Use Follow pitch for expressive runs that should remain free.

This new target-selection control is currently in the browser Studio. The
native plug-in still has the previous target-selection behavior.

Saved v1 settings migrate to v2 with amount divided by four and the original
0 ms hold / 45 ms release. Existing settings therefore retain their previous
intensity; selecting a new factory preset loads the expanded controls.

The browser JS and native C++ engines are separate implementations, not
bit-identical audio. Formants are not preserved. Large tuning
shifts can change vowel timbre; consonants and expressive/noisy singing still
need listening evaluation on real recordings. Use one dry voice, not a full
mix, harmonies, or reverb-heavy stems. This alpha does not offer live mic
monitoring or commercial Auto-Tune software.

## Verification

`npm run test:vocals` covers actual serial-buffer routing, blend endpoints,
harder rendered vibrato correction, settings migration, envelope behavior,
pitch convergence, synth octave/retuning, noise
release, dry stereo alignment at 44.1/48/96 kHz, key-preserving presets, custom
notes, sample-accurate duration, PCM layout, clipping indication, cancellation
and replacement of an in-flight worker source. `npm run test:amp` covers the
shared guitar engines and their existing browser integration.
Anchoring tests include actual rendered downward drift at 44.1/48/96 kHz,
initial pitch errors, silence and brief dropouts, deliberate legato changes,
scale/bypass resets, downstream synth pitch, and both modes on the real demo.

For UI checks, load the featured vocal; play, compare, seek, loop, switch presets,
edit notes while rendering, then download. Re-import that WAV to exercise the
file decoder. Check an unsupported file, keyboard controls and a narrow screen.
