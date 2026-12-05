# Amp Playground 0.1.0-alpha.4

**ALPHA / PRE-RELEASE**

This alpha makes the **five preset slots editable tabs**, each with a
**Single / Blend** choice and its sound controls. The browser playground and
native Live/Studio plug-ins share the same mode and portable-file contract.

- **Single** plays one effect chain, A. **Blend** exposes A and B with the
  Morph control. Switching to Single retains B's settings and the Morph
  position, so returning to Blend restores that mix. Morph automation cannot
  bring hidden B into the audio while Single is selected.
- Direct edits to an active preset tab stay with that preset when you switch
  tabs or recall it with keys or camera gestures. Ordinary DAW automation
  changes the current sound without overwriting the saved slot. **Store**
  remains available to capture the complete current sound or copy it to a
  chosen slot.
- Portable `.amp-preset.json` sounds and `.amp-bank.json` banks now export
  **format version 2**, including Single/Blend mode. Both importers still read
  alpha.3 version 1 files as Blend, preserving their previous A/B behavior.
  Alpha.3 cannot read version 2 files; update both ends before exchanging new
  exports.
- **Import bank...** replaces the five saved slots and their names without
  changing the sound currently playing. Editing stays detached from the new
  bank until you select a tab or deliberately store the current sound.
  Bank exports use the saved tab sounds; their names and settings persist in
  DAW sessions.
- The native **Presets** page retains sound/bank import and export and
  diagnostic reports. A native sound import loads immediately. The browser's
  **Library** page previews a file before adding a sound to its library or
  replacing its five slots; Dynamics and signal order are inside Tone.
- Output gain and Clean comparison stay local. Files contain settings and
  names, without audio, camera state, credentials, or device configuration.
  Invalid or incompatible files are rejected before any sound or slot changes.
  See **docs/PRESET_FILES.md** for the versioned format.
- **Copy diagnostic report** copies product/build, host, OS, sample rate,
  block size, latency and camera state for a bug report. Camera URLs/tokens,
  file paths and sound contents are excluded; nothing is sent automatically.

The browser and native DSP implementations still differ in drive, dynamics,
and room sound. Portable settings are not a promise of identical audio.
Live retains original-audio pitch settings in files and slots for exchange,
but does not process that stage.

Camera and keyboard controls remain available on **Camera / keys**. Hold
**1–5 fingers** to recall slots or a **closed fist** for Clean comparison;
the focused native editor's top-row or numpad **1–5** recalls slots, and **0**
selects Clean. The optional camera companion works offline with its embedded
runtime and model; frames remain in the browser. Keep the companion visible
while tracking. Native audio and number keys do not require a camera.

The two native products retain their existing DSP modes. All **64 released
parameter IDs and indices** remain stable; the new `tone.mode` parameter is
appended, for 65 host parameters and 63 portable parameters:

- **Live:** no added fixed processing buffer; original-audio spectral pitch is
  omitted. Synth oscillator octaves remain available.
- **Studio:** original-audio spectral pitch with aligned clean comparison and
  bypass. Its fixed delay is 2,048 samples, or **42.67 ms at 48 kHz**;
  at 96 kHz it is 4,096 samples.
- **Synth tracking:** monophonic. Controlled tests produced a first pitch
  estimate at about **37 ms**. Note acquisition is separate from Live's zero
  fixed buffering; real input, audio interfaces, and host buffers affect
  response. This alpha does not promise sub-10-ms physical monitoring latency.

Download the ZIP for your operating system. macOS contains universal Apple
silicon/Intel **AU and VST3** bundles targeting macOS 11 or newer. Windows
contains **x64 VST3** bundles for Windows 10/11 and needs Microsoft's Visual C++
v14 x64 runtime. Linux contains **x86-64 VST3** bundles built on Ubuntu 24.04
(GLIBC 2.38 / GLIBCXX 3.4.32 or newer).
Read the included **README.md** for installation and the current feature limits.
The macOS package includes a user-scope installer with backups. These are
development binaries without Developer ID signing or notarization.

Each ZIP includes `BuildManifest.json` with the exact source revision and binary
hashes. `SHA256SUMS.txt` checks the three download archives. Before publication,
the matching CI run must pass all three native build/test jobs, browser and
companion tests, actual JavaScript/C++ preset round trips, both Linux editor
suites, both macOS AU validations and architecture checks, and Linux VST3
pluginval. Automated tests do not establish physical-camera recognition
quality, real monitoring response, or compatibility with every DAW.
