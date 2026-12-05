# Amp Playground 0.1.0-alpha.3

This alpha adds **portable sound files, five-slot banks, and diagnostic
reports** to Amp Playground Live and Studio. Sounds can now move between the
browser playground and native plug-ins while retaining both chains, synth
settings, shared dynamics, Morph, and the complete effect order.

- Open the new **Presets** page to rename the current sound, export or import
  an `.amp-preset.json` sound, or export or import an `.amp-bank.json` bank.
  A native sound import loads immediately. A bank import replaces the five
  saved slots and their names without changing the sound currently playing;
  recall a slot when ready.
- Bank exports use the five stored snapshots. Store current edits in a slot
  first to include them. Imported banks and their names persist in DAW sessions.
- In the browser's **Presets** panel, download the current tone or five-slot
  bank, or import a file and review its preview before adding a sound to the
  library or replacing the slots.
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

The two native products retain their existing DSP modes and 64 parameter IDs:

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
