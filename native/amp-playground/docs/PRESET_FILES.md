# Portable sound and bank files

Updated for **Amp Playground 0.1.0-alpha.8**. The browser playground and
native Live/Studio plug-ins export format version 3 and also import
version 1 and 2 files from earlier alphas. A file
contains settings and names; it does not contain a recording or an impulse
response. The native DAW session format remains separate.

## Use the files

### Native Live and Studio

Open **Presets**. Use **Rename current** before exporting if you want to change
the current sound's name. **Export sound...** saves the current settings as
`.amp-preset.json`; **Import sound...** validates a sound file and loads it
immediately. When a preset tab is active, a sound import replaces that tab's
sound; otherwise it loads a separate current sound. Rename updates the active
tab's name when there is one. Output gain and Clean comparison remain at
their current values.

Each of the five preset tabs has a **Single / Blend** choice. Single plays
chain A and keeps B's settings and Morph position for a later return to
Blend. Both modes retain the complete sound in the exported file.
Each chain also keeps its own correction enable, amount, retune speed, and
12 allowed-note choices. The keyboard uses pitch classes C through B in every
octave. All notes start enabled and correction starts off. An empty allowed
set is valid: it bypasses correction without clearing manual transposition.

Direct control edits made while a preset tab is active update that tab's
saved sound. Ordinary DAW automation changes the current sound without
overwriting its saved slot. **Store** deliberately captures the complete
current settings into a chosen slot, including a sound that is not currently
associated with a tab.

Give the five-slot bank a name, then use **Export bank...** to save
`.amp-bank.json`. Exports contain the five stored tab snapshots and their
saved names. If you want to capture the currently automated sound or an
unassigned current sound, use Store and a slot before exporting the bank.

**Import bank...** validates the entire bank, then replaces all five saved slots
and their names together. It retains the currently audible sound and local
Output/Clean controls, and clears the current slot and editing association.
Subsequent edits to that detached current sound cannot overwrite an imported
slot. Select a tab when you want to hear and edit the imported bank. The bank
name and slots are saved with the DAW session.

Cancelling a native file picker does not change the sound or slots. A failed
read, validation or write is reported in the Presets page. Exports use a
temporary sibling file before replacement so a failed write does not leave
a partially written destination.

### Browser playground

The Tone panel's five preset tabs each keep an independent editable sound.
Their Single/Blend switch, model selection, effect controls, dynamics and
stage order update the selected tab immediately. Dynamics and signal order
open inside the Tone workspace. These edits do not rewrite
the original library sound. **Save library copy** creates a separate reusable
library entry. **Load tone** from the library loads a detached **Current
sound**; assign a library sound to a slot to replace that tab's saved sound,
then select the tab to play and edit it.

In **Library**, use **Download current tone** or name and download the
**five-slot bank**. Choose **Import tone or bank** to see the name, source and
included sounds before committing the import.

For a sound, **Add tone to library** adds a new saved browser entry; use
**Load tone** to hear it. For a bank, **Replace five slots** replaces their
assignments without erasing the existing library or changing the current
sound. Replacing a bank cancels any queued recall. Cancelling the preview
leaves the current sound, library and slots unchanged.

## Format version 3

The file is UTF-8 JSON, no more than **128 KiB** (131,072 bytes). The only
top-level fields are:

| Field | Required value |
| --- | --- |
| `format` | String `"amp-playground"` |
| `version` | Number `3` for new exports; `1` and `2` are accepted using the legacy contracts below |
| `kind` | `"preset"` for one sound, or `"bank"` for five slots |
| `name` | Sound or bank name |
| `origin` | `"browser"`, `"native-live"`, or `"native-studio"` |
| `tones` | Exactly one tone for a preset; exactly five ordered tones for a bank |

Each tone has exactly three fields: `name`, `parameters`, and `order`.
The five tones in a bank correspond to slots 1 through 5 in array order.
Origin identifies the exporter; it does not restrict which product may import
a file, and it is not a signal that the file is trusted.

Both codecs reject control characters in U+0000–U+001F and U+007F–U+009F,
NUL and unpaired UTF-16 surrogates in the raw name before trimming. Tabs and
newlines are forbidden even at the beginning or end of a name. Other
surrounding whitespace is trimmed using the same ECMAScript rules in both
codecs, including non-breaking space and BOM. The resulting name must contain
1–40 Unicode code points. Unicode names may use accents or supplementary
characters; code points, not UTF-8 bytes, determine the length limit.

### Parameters

Version 3 `parameters` contains exactly **93 stable parameter IDs**: all native tone
parameters except `output.gain` and `effects.bypass`. Values are JSON
numbers in the physical units below, not normalized host automation values.
Booleans use numeric `0` or `1`, not JSON `true` or `false`.
Choices and integer parameters must be integral.

Each paired row requires both the `a.` and `b.` IDs independently.

| Parameter IDs | Inclusive range | Unit | Type |
| --- | --- | --- | --- |
| `morph` | 0 to 1 | unitless | number |
| `tone.mode` | 0 to 1 | unitless | integer choice: 0 Single, 1 Blend |
| `a.drive` / `b.drive` | 0 to 1 | unitless | number |
| `a.tone.cutoff` / `b.tone.cutoff` | 200 to 12000 | Hz | number |
| `a.delay.mix` / `b.delay.mix` | 0 to 0.8 | unitless | number |
| `a.delay.feedback` / `b.delay.feedback` | 0 to 0.8 | unitless | number |
| `a.delay.time` / `b.delay.time` | 0.04 to 1.5 | s | number |
| `a.delay.sync` / `b.delay.sync` | 0 to 1 | unitless | 0 or 1 |
| `a.delay.division` / `b.delay.division` | 0 to 5 | unitless | integer choice |
| `a.reverb.mix` / `b.reverb.mix` | 0 to 0.8 | unitless | number |
| `a.pitch.enabled` / `b.pitch.enabled` | 0 to 1 | unitless | 0 or 1 |
| `a.pitch.semitones` / `b.pitch.semitones` | -24 to 12 | st | integer |
| `a.pitch.cents` / `b.pitch.cents` | -100 to 100 | ct | number |
| `a.pitch.mix` / `b.pitch.mix` | 0 to 1 | unitless | number |
| `a.correction.enabled` / `b.correction.enabled` | 0 to 1 | unitless | 0 or 1 |
| `a.correction.amount` / `b.correction.amount` | 0 to 1 | unitless | number |
| `a.correction.speed` / `b.correction.speed` | 0.005 to 0.3 | s | number |
| `a.correction.note.c` / `b.correction.note.c` | 0 to 1 | unitless | 0 or 1: allow C |
| `a.correction.note.cs` / `b.correction.note.cs` | 0 to 1 | unitless | 0 or 1: allow C♯ / D♭ |
| `a.correction.note.d` / `b.correction.note.d` | 0 to 1 | unitless | 0 or 1: allow D |
| `a.correction.note.ds` / `b.correction.note.ds` | 0 to 1 | unitless | 0 or 1: allow D♯ / E♭ |
| `a.correction.note.e` / `b.correction.note.e` | 0 to 1 | unitless | 0 or 1: allow E |
| `a.correction.note.f` / `b.correction.note.f` | 0 to 1 | unitless | 0 or 1: allow F |
| `a.correction.note.fs` / `b.correction.note.fs` | 0 to 1 | unitless | 0 or 1: allow F♯ / G♭ |
| `a.correction.note.g` / `b.correction.note.g` | 0 to 1 | unitless | 0 or 1: allow G |
| `a.correction.note.gs` / `b.correction.note.gs` | 0 to 1 | unitless | 0 or 1: allow G♯ / A♭ |
| `a.correction.note.a` / `b.correction.note.a` | 0 to 1 | unitless | 0 or 1: allow A |
| `a.correction.note.as` / `b.correction.note.as` | 0 to 1 | unitless | 0 or 1: allow A♯ / B♭ |
| `a.correction.note.b` / `b.correction.note.b` | 0 to 1 | unitless | 0 or 1: allow B |
| `a.synth.enabled` / `b.synth.enabled` | 0 to 1 | unitless | 0 or 1 |
| `a.synth.mix` / `b.synth.mix` | 0 to 1 | unitless | number |
| `a.synth.wave` / `b.synth.wave` | 0 to 3 | unitless | integer choice |
| `a.synth.octave` / `b.synth.octave` | -1 to 1 | unitless | integer |
| `a.synth.wave2` / `b.synth.wave2` | 0 to 3 | unitless | integer choice |
| `a.synth.octave2` / `b.synth.octave2` | -1 to 1 | unitless | integer |
| `a.synth.detune` / `b.synth.detune` | -25 to 25 | ct | number |
| `a.synth.oscMix` / `b.synth.oscMix` | 0 to 1 | unitless | number |
| `a.synth.cutoff` / `b.synth.cutoff` | 120 to 8000 | Hz | number |
| `a.synth.resonance` / `b.synth.resonance` | 0.5 to 6 | Q | number |
| `a.synth.attack` / `b.synth.attack` | 0.002 to 0.4 | s | number |
| `a.synth.release` / `b.synth.release` | 0.02 to 1.2 | s | number |
| `a.synth.glide` / `b.synth.glide` | 0 to 0.2 | s | number |
| `gate.enabled` | 0 to 1 | unitless | 0 or 1 |
| `gate.threshold` | -90 to -15 | dB | number |
| `gate.attack` | 0.001 to 0.05 | s | number |
| `gate.hold` | 0 to 0.5 | s | number |
| `gate.release` | 0.02 to 1 | s | number |
| `compressor.enabled` | 0 to 1 | unitless | 0 or 1 |
| `compressor.threshold` | -60 to 0 | dB | number |
| `compressor.ratio` | 1 to 20 | :1 | number |
| `compressor.attack` | 0.001 to 0.1 | s | number |
| `compressor.release` | 0.03 to 1 | s | number |
| `compressor.makeup` | -12 to 18 | dB | number |

Wave choices are `0` saw, `1` square (browser pulse), `2` triangle,
and `3` sine. Oscillator octaves are `-1`, `0`, or `1`.
Delay division choices `0` through `5` correspond to 0.25, 0.5, 0.75,
1, 1.5 and 2 beats. Fractional pitch cents are retained.

`tone.mode` selects one chain (`0`, Single) or an A/B blend (`1`, Blend).
Single's effective audible blend is A-only regardless of `morph`, but the
stored `morph` and every `b.` parameter remain intact. Returning to Blend
uses that retained Morph position. Single is one configurable effect chain,
not a restriction to exactly one processing stage.

`correction.enabled` defaults to `0`, `correction.amount` to `1`,
`correction.speed` to `0.05` seconds, and every `correction.note.*` to `1`.
The 12 note fields apply in every octave and may all be `0`; in that case
correction contributes no retuning. Each side's `pitch.mix` is shared by
correction and manual transposition. The correction target is selected after
any enabled semitone/cents transposition, so the keyboard describes the
allowed output pitch classes. Disabling correction or all its allowed notes
does not disable manual transposition.

### Reading versions 1 and 2

A version 1 document retains the same top-level and tone keys but contains
exactly the original **62** portable parameters, with no `tone.mode` entry.
It is validated against that original contract and imported with
`tone.mode = 1` (Blend). No inference is made from an endpoint Morph value:
a legacy sound at 0% or 100% keeps its original A/B semantics.

A version 2 document contains exactly **63** portable parameters: the same
62 plus `tone.mode`. It retains its explicit Single/Blend choice. Neither
legacy version contains correction fields. Both import with correction off,
amount `1`, speed `0.05` seconds, and all 12 notes enabled independently on A
and B. These defaults preserve the previous sound.

The codecs reject a version 1 document that includes `tone.mode`, a version
2 document that omits it, and either legacy version containing correction
fields. They do not discard unknown parameters or fill incomplete current
files. All new exports use version 3, including sounds first imported from
version 1 or 2. Earlier readers reject version 3 with an unsupported-version
message; update both products to **alpha.7 or later** to exchange new files.

Finite continuous values may exceed a boundary only by the codec's floating
point tolerance, `max(1e-7, (maximum - minimum) * 1e-7)`; accepted boundary
values are clamped to the declared range. Larger excursions are rejected.
This accommodates native float serialization without silently repairing an
invalid sound. Discrete values still must represent a valid choice.

### Routing

`order` is an array containing every stage below exactly once, in the order
shared by both chains:

```json
["gate", "compressor", "synth", "pitch", "drive", "filter", "delay", "reverb"]
```

Any permutation is valid. Duplicate, missing and unknown stages are rejected.
Correction and manual transposition both belong to `pitch`; correction does
not add a ninth stage or change the saved order contract.

### Rejection and atomicity

Both importers validate the complete file before mutating sound or slot state.
They reject missing or extra fields, unsupported format/version/origin,
invalid types, missing or extra parameter IDs, nonfinite or out-of-range
numbers, invalid names and invalid routing.

They also reject malformed JSON, trailing data, duplicate object keys
(including equivalent escaped keys), malformed escapes, invalid UTF-8,
unpaired surrogates, and nesting deeper than 16 containers. Before numeric
parsing, each JSON number is limited to 18 digits in its integer portion:
the minus sign is excluded, and the count stops at the decimal point or
exponent. An exponent is limited to three digits, excluding its optional
`+` or `-` sign; leading zeros count toward this limit. Both checks run
before parsing to bound the parser's integer and exponent accumulators.
Valid exporter output stays within these limits. A malformed later
tone cannot partially replace an earlier bank slot.

## What stays local

Output gain, Clean comparison, camera or device state, credentials, audio,
transport and tempo are not stored in portable files. Tempo-synchronized
delay follows the destination's current tempo. A bank import does not turn
on effects or recall a slot; normal explicit slot recall retains the existing
performance behavior.

Browser model names are starting-point labels and are not part of the
contract. Imported browser tones use the normal warm/space labels with every
explicit portable setting applied. This does not replace saved parameters
with the model defaults.

## Compatibility and sound

All three supported versions preserve their portable settings, but native and browser
audio are not guaranteed to be identical. Their drive, dynamics and room
implementations differ. Native Live retains original-audio transpose and correction parameters
when importing, exporting and storing slots; it does not process that stage.
Use Studio or the browser to hear original-audio pitch processing. Synth
oscillator octaves remain active in Live.
Correction is monophonic; it does not tune the individual notes of a chord.
Studio shares its existing pitch processor and fixed alignment buffer with
correction. Retune speed and pitch-detection time affect the audible response
separately from host-reported delay. Live adds no fixed correction buffer.

The file version and internal plug-in version are distinct: format version
`1` was introduced with alpha.3, version `2` added Single/Blend in alpha.4,
and version `3` adds the 30 correction parameters in alpha.7. The numeric
JUCE product version stays `0.1.0`. The first 65 native host parameter IDs,
indices and AU version hints remain stable. `tone.mode` stays at zero-based
index 64 with hint 2; correction uses indices 65–94 with hint 3. The original
indices 0–63 retain hint 1. Older DAW state without mode restores Blend, and
state without correction restores the new effect off with all notes enabled.

Alpha.6's native stage drag/drop changes the existing saved stage order; it
does not add parameters or change the portable format. The same order is
retained in the active tab, DAW state, sounds and banks. Existing format
version 2 files remain readable; new exports require alpha.7.

## Developer verification

The JavaScript codec and the native `PresetFile` codec each validate the
same contract. `AmpPresetFileTests` runs native self-tests with no arguments.
Its `--write-fixtures <directory>` mode creates a real preset and bank;
`--import <input> --export <output>` validates and re-exports an actual file.

From the repository root after building:

```sh
node --test scripts/amp-*.test.mjs native/amp-playground/companion/app.test.mjs
node scripts/amp-preset-interop.mjs --native build/amp/AmpPresetFileTests
```

On Windows with a Visual Studio build, use
`build/amp/Release/AmpPresetFileTests.exe`. The CI gate runs the cross-language
checks against the just-built executable on all three platforms. See
[VALIDATION.md](VALIDATION.md) for evidence and the limits of the checks.

Every public alpha.8 ZIP includes this document. The release-preparation
script compares it with the exact source revision before publishing the
packages and their SHA-256 checksums.
