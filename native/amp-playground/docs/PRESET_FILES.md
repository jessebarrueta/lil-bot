# Portable sound and bank files

Available in **Amp Playground 0.1.0-alpha.3**. The browser playground and
native Live/Studio plug-ins exchange the same versioned JSON format. A file
contains settings and names; it does not contain a recording or an impulse
response. The native DAW session format remains separate.

## Use the files

### Native Live and Studio

Open **Presets**. Use **Rename current** before exporting if you want to change
the current sound's name. **Export sound...** saves the current settings as
`.amp-preset.json`; **Import sound...** validates a sound file and loads it
immediately. Output gain and Clean comparison remain at their current values.

Give the five-slot bank a name, then use **Export bank...** to save
`.amp-bank.json`. Exports contain the stored slot snapshots and their saved
names. Unsaved current edits are not substituted into a slot: use Store and a
slot first to include those edits.

**Import bank...** validates the entire bank, then replaces all five saved slots
and their names together. It retains the currently audible sound and local
Output/Clean controls, and clears the current slot association. Recall a slot
when you want to hear the imported bank. The bank name and slots are saved
with the DAW session.

Cancelling a native file picker does not change the sound or slots. A failed
read, validation or write is reported in the Presets page. Exports use a
temporary sibling file before replacement so a failed write does not leave
a partially written destination.

### Browser playground

In **Presets**, use **Download current tone** or name and download the
**five-slot bank**. Choose **Import tone or bank** to see the name, source and
included sounds before committing the import.

For a sound, **Add tone to library** adds a new saved browser entry; use
**Load tone** to hear it. For a bank, **Replace five slots** replaces their
assignments without erasing the existing library or changing the current
sound. Replacing a bank cancels any queued recall. Cancelling the preview
leaves the current sound, library and slots unchanged.

## Format version 1

The file is UTF-8 JSON, no more than **128 KiB** (131,072 bytes). The only
top-level fields are:

| Field | Required value |
| --- | --- |
| `format` | String `"amp-playground"` |
| `version` | Number `1` |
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

`parameters` contains exactly **62 stable parameter IDs**: all native tone
parameters except `output.gain` and `effects.bypass`. Values are JSON
numbers in the physical units below, not normalized host automation values.
Booleans use numeric `0` or `1`, not JSON `true` or `false`.
Choices and integer parameters must be integral.

Each paired row requires both the `a.` and `b.` IDs independently.

| Parameter IDs | Inclusive range | Unit | Type |
| --- | --- | --- | --- |
| `morph` | 0 to 1 | unitless | number |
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

Version 1 preserves the complete portable settings, but native and browser
audio are not guaranteed to be identical. Their drive, dynamics and room
implementations differ. Native Live retains original-audio pitch parameters
when importing, exporting and storing slots; it does not process that stage.
Use Studio or the browser to hear original-audio pitch processing. Synth
oscillator octaves remain active in Live.

The file version and internal plug-in version are distinct: format version
`1` is introduced with alpha.3, while the numeric JUCE product version stays
`0.1.0`. The 64 native host parameter IDs and existing DAW state stay stable.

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

Every public alpha.3 ZIP includes this document. The release-preparation
script compares it with the exact source revision before publishing the
packages and their SHA-256 checksums.
