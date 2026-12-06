# Amp Playground — native plug-ins

**Version 0.1.0-alpha.8 · ALPHA / PRE-RELEASE**

The native instrument from Enormous Brain's Amp Playground: two independent
guitar effect chains, five editable presets with Single/Blend modes, a
continuous A/B morph fader, and a two-oscillator guitar synth. This directory
builds real VST3 plug-ins and macOS Audio Units from a
portable C++17 DSP engine and a JUCE editor. The DAW supplies audio directly.

## Choose the version for the job

| | Amp Playground Live | Amp Playground Studio |
| --- | --- | --- |
| Guitar amp/effect chains, morph and dynamics | Yes | Yes |
| Monophonic guitar synth and oscillator octaves | Yes | Yes |
| Original guitar audio pitch transposition | Unavailable; stage bypassed | Yes, spectral pitch pedal |
| Monophonic pitch correction with an allowed-note keyboard | Settings retained for exchange | Yes, independently on A and B |
| Fixed processing buffer at 48 kHz | **0 samples** | **2,048 samples / 42.67 ms** |
| Main purpose | Playing and recording guitar | Editing/mixing recorded tracks |

Both versions expose the same 95 parameter IDs. All 65 previously released
IDs and indices are unchanged; 30 correction controls are appended. Live
retains original-audio transpose and correction settings in compatible
snapshots, but does not process that stage. Its correction keyboard can store
note choices for Studio without adding processing latency. The synth's
oscillator octaves work in Live. The two products have different plug-in IDs
so they can coexist in the same session.

**Zero added buffering is not zero note-detection time.** The synth follows one
played note, with an observation window before it identifies the pitch. Its
attack, glide and release controls affect the audible response further. This
build does not claim sub-10-ms synth note acquisition or physical
guitar-to-speaker round-trip latency. The original target remains under 10 ms
of added processing latency for a future live original-audio pitch shifter;
that algorithm has not been delivered here.

Studio keeps its processing delay fixed as parameters, routing, and bypass
change. At 44.1 kHz it reports 2,048 samples (46.44 ms); at 96 kHz it reports
4,096 samples (42.67 ms). The unshifted branch and clean comparison receive the
same alignment delay. Intentional echo/reverb and synth response are separate.

## Install and play

Use the package built for your operating system. A Linux VST3 cannot run on a
Mac; Logic uses the Audio Unit `.component` version.

For a macOS package, quit Logic or the other DAW, extract the complete ZIP,
then run `bash install-macos.sh` from the extracted package directory. It
checks all four bundles before installing both versions into your own Audio
Plug-Ins folders and keeps backups of existing copies. Reopen Logic and insert
**Audio Units → Enormous Brain → Amp Playground Live** on an audio track.
Public macOS downloads must pass Developer ID signing, Apple notarization,
stapled-ticket checks, and validation of the extracted package. Local development
artifacts do not establish those results. See [MACOS_DISTRIBUTION.md](docs/MACOS_DISTRIBUTION.md)
for signing and Logic troubleshooting, and [BUILDING.md](docs/BUILDING.md) for
building, installation, validation, and the Windows/Linux locations.

Connect an audio interface, enable input monitoring in your DAW, and begin at
a low monitoring level. The plug-in requires no browser audio, account, API
key, external service or camera. It also processes an existing guitar region.

### Controls

- **Five preset tabs:** select a tab to play and edit its sound. Direct control
  edits stay in that preset when you switch tabs. The presets are embedded in
  the DAW session, not pointers to mutable factory data. Ordinary DAW
  automation changes the playing sound without overwriting a saved preset.
- **Single / Blend:** each preset chooses one effect chain or two. Single
  plays A; Blend exposes A and B plus Morph. B's settings and the Morph
  position are retained in Single, ready for a return to Blend. Morph
  automation cannot make hidden B audible in Single.
- **Morph:** in Blend, continuously crossfades two separately running chains. A and B
  keep their own synth, filter, echo and room histories. The gain law is
  linear, as in the playground; the center does not boost identical signals.
- **Factory sounds:** the 13 playground sounds plus **Deep current**, an
  original starting point for the Deep direction discussed with Jesse.
  It is not a clone or an imported GS-5 preset. Choosing a factory sound while
  a preset tab is active replaces that tab's sound; without an active tab it
  loads a separate current sound.
- **Store:** choose a destination tab to capture the complete current sound,
  including its mode and stage order. Use it to copy a sound to another tab
  or deliberately capture the current result of DAW automation.
- **Effects / Synth voice / Synth shape / Pitch / Dynamics:** edit each side
  independently in Blend, or edit the single A chain in Single, with shared
  gate and compressor settings. Drag a stage in the eight-stage signal strip
  to its new position, or select it and use **Earlier / Later**. The insertion
  marker previews the move; the sound's order changes once on a valid drop.
  Drop outside the strip or press **Escape** to cancel. A change to the active
  preset or route also cancels an unfinished drag. A gate after reverb can
  chop its tail.
- **Clean comparison:** skips the effect chains but retains the input trim,
  final peak shaping and output control. The DAW's own bypass is separate,
  unity-gain dry audio with the product's fixed alignment delay.
- **Tempo-synced delay:** uses the DAW's BPM. Continuous Morph automation is
  never quantized. Preset/slot recall is immediate; bar-queued recall is not
  implemented in this native alpha.
- **Camera / keys:** optionally control the five saved performance slots and
  Clean comparison using a local camera companion, or the focused editor's
  number keys. These controls use the same saved slots as the performance row.

### Pitch correction in Studio

Open **Pitch**, choose **Correction**, and enable it. The small keyboard
selects allowed pitch classes from C through B in every octave; its keys
change the allowed notes rather than play an instrument. All 12 notes start
enabled, and correction itself starts off so existing sounds stay intact.
Each side has independent settings in Blend; Single uses A and retains B.

While audio plays, a **blue circle and key highlight** show the nearest
incoming note; an **orange diamond** shows the allowed correction target.
Input and target can share a key. The input marker stays visible when that
key is excluded, and works with correction off, Amount at zero, or no notes
allowed, so you can choose notes while listening. The readout includes the
octave and follows audio entering that side's Pitch stage, including any
effects before it. Target includes manual transposition; partial Amount may
leave the actual result between the input and target. Silence, Clean, or
stopped playback clears the markers. Monitoring runs only for a visible
Studio Correction keyboard and changes no preset, automation, audio, or
latency. The browser playground has the same input/target display.

**Amount** sets how far the note moves toward the nearest allowed target.
**Retune speed** ranges from 5 to 300 ms, with a 50 ms default; shorter times
approach the target faster. The detector still needs time to identify a
stable note, so this control is not an end-to-end latency setting.
**Pitch blend** is the shared dry/processed mix for Correction and Transpose.
You can use correction alone or alongside manual semitone/cents transposition;
the keyboard then selects allowed notes after that transposition.

Disabling every keyboard note bypasses correction while preserving any
enabled manual transposition. Note choices, Amount, and Retune speed stay
with the preset, DAW session, and portable sound/bank files. Direct keyboard
edits update the active tab; DAW automation changes the current sound without
overwriting that tab's saved choices.

Correction follows one pitched note at a time. Use a single melodic line;
it does not tune the individual notes of a chord. Place Pitch before strong
distortion, echo, or reverb when you want the detector to hear a clearer
signal. Studio uses its existing spectral pitch stage and fixed alignment
buffer, with no second correction buffer. Live's zero added fixed buffering
is unchanged. Real tracking and listening quality still need evaluation on
the source material; see [VALIDATION.md](docs/VALIDATION.md).

### Portable sounds and five-slot banks

The **Presets** page exchanges settings with the browser playground and with
other Live or Studio instances:

- **Rename current** gives the current sound a name and updates the active
  preset tab's name when one is selected. **Export sound...** writes
  its complete settings to an `.amp-preset.json` file; **Import sound...**
  loads one immediately, replacing the active tab's sound when there is one.
- **Export bank...** writes the five stored slot snapshots and their names to
  an `.amp-bank.json` file. Direct edits to a selected tab are already included.
  Use Store first to include an unassigned current sound or capture the
  complete currently automated settings.
- **Import bank...** replaces the five saved slots together, without changing
  the sound currently playing. It detaches the current editor from the new
  bank; select a tab when you are ready to hear and edit it.
  The imported bank name and slots are retained in the DAW session.

Files include Single/Blend mode, both chains and their correction keyboards,
the guitar synth, gate/compressor, Morph, and the
complete eight-stage order. Output gain and Clean comparison stay local;
neither a file export nor an import includes audio, camera settings, or device
configuration.

New exports use format version 3 with 93 portable parameters and require
alpha.7 or later on the receiving product. Version 1 files from alpha.3 and
version 2 files from alpha.4–alpha.6 still import with correction off and all
notes enabled. Version 1 files and older DAW sessions without a mode retain
their previous Blend behavior. Old DAW sessions without correction settings
also restore with the new effect off.

In the browser's **Library** panel, use **Download current tone** or
**Download five-slot bank**. **Import tone or bank** shows a preview before
you add a sound to the browser library or replace the five slots. Loading an
imported browser library sound is a separate action. The native and browser
engines retain their different drive, dynamics, and room implementations, so
portable settings do not promise identical audio. Live retains original-audio
transpose and correction settings for exchange, but Studio is required to
hear that native stage.

**Copy diagnostic report**, also on Presets, copies the product/build, OS,
host, sample rate, block size, reported latency, and camera state for a bug
report. It excludes camera credentials and URLs, file paths, and sound data.
Nothing is sent automatically; review and paste it when reporting a problem.
See [PRESET_FILES.md](docs/PRESET_FILES.md) for the file format and workflow.

### Camera gestures and keyboard control

Open the native **Camera / keys** page and open the camera companion. It
opens a local page in your system browser. Wait for **Connected**, then choose
**Enable camera** and grant the browser's camera permission when requested.
If connection fails, use **Retry connection**; the page explains why camera
controls are unavailable. If the plug-in session has ended, reopen the
companion from that plug-in instance.

Alpha.6 corrects a launch-link error that prevented the companion from
authenticating and left its camera control disabled. It also accepts the
previously encoded link form. After updating, close any older companion tabs
and reopen the companion from the updated plug-in.

The camera is optional. Its controller loads only when you choose **Enable
camera**, and reconnecting does not restart capture. Opening the companion,
loading a session, or scanning the plug-in does not turn it on. Manual controls
can connect even if the optional camera controller cannot load.

| Control | Action |
| --- | --- |
| Hold 1–5 fingers, including the thumb | Recall performance slot 1–5 and enable its effects |
| Hold a closed fist | Select Clean comparison (effects off) |
| Keys `1`–`5`, with the plug-in editor focused | Recall the corresponding performance slot |
| Key `0`, with the plug-in editor focused | Select Clean comparison |

Hold a complete, visible pose until its progress indicator fills. A stable
pose triggers once; show a different pose or lower your hand before repeating
it. Missing or uncertain hand landmarks do not count as a fist. Commands take
effect immediately after recognition, without waiting for a musical bar.
Alpha.7 accepts loosely curled unused fingers and a thumb resting across or
beside the palm, so numbered gestures do not require a tight grip. Any
combination of raised fingers counts, including the thumb. A numbered pose
needs a steady 520 ms hold; Clean still requires a deliberate closed fist for
650 ms. Keep your palm facing the camera and your whole hand visible.
The keyboard controls are local to the focused plug-in editor; they are not
system-wide shortcuts, and a DAW may reserve or intercept a key.

**Keep the companion window visible while using gestures.** The controller
stops when its page is hidden or closed, and background browser pages may
pause their frame callbacks. You can focus the DAW while leaving the small
camera window visible beside it. Stop the camera in the companion or close
its page when finished.

The camera model, WASM runtime, and controller are embedded in each plug-in.
They are served through a connection restricted to this computer and work
without an internet connection. Camera frames stay in the browser; Amp
Playground does not record them or upload them to an external service. Only
control events reach the plug-in. This feature does not request microphone
access, and the DAW's audio path remains native. A compatible browser with
WebGL and camera access is required for gestures; manual controls and focused
keyboard shortcuts do not need a browser or camera.

### Guitar synth and Morph automation

Use clean single-note playing for the guitar synth. Both oscillators follow
the same detected note; they do not extract individual notes from a chord.
Each has Saw, Square, Triangle or Sine and its own octave. Oscillator 2 also
has detune. Oscillator balance, guitar/synth mix, pitch mix and the A/B Morph
are separate controls. Studio's manual transposition shifts the incoming
audio, including multiple pitches, without requiring a detected note.
Correction adds a separate monophonic detector at the Pitch stage and shares
the spectral processor and Pitch blend control. Its spectral window can
soften transients or color the sound; correction does not add polyphonic
note separation or independent formant control.

In Blend mode in Logic, show automation, choose this Audio Unit's **Morph** parameter and
draw or record its curve. The same parameter controls the editor, DSP and
saved session. The editor sends proper automation gestures; the engine
smooths continuous morph changes with the playground's 18 ms time constant.
Single/Blend is also a host parameter. Direct editor changes update the
selected tab's saved fields; automation playback does not rewrite that bank.

## Implementation and current boundaries

The common core has no JUCE, DOM or Web Audio dependency. It owns its buffers
before rendering, uses bounded processing and supports changing block sizes.
The native wrapper publishes complete recalls without taking its state mutex
from the audio callback. Scalar controls are atomic host parameters. Routing
and full sound changes use preallocated banks and short output crossfades.
Correction's allowed-note set is represented by 12 Boolean host parameters
per side. It observes the signal entering that side's Pitch stage, selects
an allowed target after any manual transpose, and adjusts the existing
spectral ratio. Analysis storage is preallocated; note acquisition and retune
response are separate from the host-reported fixed delay.

The browser's gate, mono pitch detector, oscillator behavior, spectral pitch
algorithm, parameter ranges and factory settings form the reference for this
port. The native compressor, drive and stereo room are causal implementations
selected for this first build. The room is a Schroeder design instead of the
browser's random convolution impulse, and drive does not yet use the browser's
2× oversampling. **Sound identity with the browser is not claimed.**

The playground also supports the correction keyboard and format 3 settings.
In the browser, keep Guitar synth before Pitch / tune when combining correction
with downward transposition: a synth placed afterward tracks the corrected
audio and can lose notes shifted below its 65 Hz detection floor. Studio's
native clean-reference path follows the changing correction ratio and retains
that low-note route. Both engines tune one pitched note at a time.

The native editor is drawn with JUCE controls in the playground's
warm white/orange/charcoal style. It does not embed the Three.js scene. Camera
recognition runs in the optional local browser companion, outside the DAW's
audio callback. The browser's audio-loop player/importer, bar-queued recall,
and a WASM build remain outside this native alpha. The architecture leaves the C++ engine reusable for a later WASM
AudioWorklet. The browser audio engine remains separate; the playground links
to the native alpha downloads.

## Build and verify

```sh
cmake -S native/amp-playground -B build/amp -DCMAKE_BUILD_TYPE=Release
cmake --build build/amp --parallel 4
ctest --test-dir build/amp --output-on-failure -LE installed-au
```

For a universal Mac build, use `scripts/build-macos.sh` inside this directory.
The CI workflow builds Linux/Windows VST3 and universal macOS AU/VST3, tests
the native engine, wrapper, preset codec and browser/native file exchange.
Linux additionally runs the real editor interaction suites under Xvfb and
validates VST3 with pluginval; Apple's `auval` checks the Mac artifacts. The Mac
job also installs the extracted package and loads and renders both actual AU
Cocoa editors in mono and stereo. A workflow definition alone is not a
successful build; use the actual run results and [VALIDATION.md](docs/VALIDATION.md).

The code and tests are split into `core/`, `plugin/`, and `tests/`; dependency
pins, packaging and installation are described in [BUILDING.md](docs/BUILDING.md).
See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for framework/SDK notices.
