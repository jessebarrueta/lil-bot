# Amp Playground 0.1.0-alpha.2

This alpha adds **camera gestures and focused keyboard controls** to Amp
Playground Live and Studio. Existing sessions retain the same 64 parameter
IDs, two amp/effects chains, saved performance slots, and guitar synth.

- Open the **Camera / keys** page to start the optional local browser companion.
  Hold **1–5 fingers** to recall the corresponding performance slot; hold a
  **closed fist** for **Clean comparison**. Recall is immediate after gesture
  recognition, without waiting for a bar.
- With the native editor focused, keys **1–5** recall slots and **0** selects
  Clean comparison. These are local plug-in shortcuts, not global hotkeys.
- The camera runtime and model are embedded and work offline. Camera frames
  remain in the browser; only control events reach the plug-in. No external
  camera upload or microphone access is used.
- **Keep the camera companion visible.** It stops when hidden or closed;
  background browser pages can pause tracking. Native audio processing and
  manual controls do not require the companion.

The two native products retain their existing DSP modes:

- **Live:** no added fixed processing buffer; original-audio spectral pitch is
  omitted. Synth oscillator octaves remain available.
- **Studio:** original-audio spectral pitch with aligned clean comparison and
  bypass. Its fixed delay is 2,048 samples, or **42.67 ms at 48 kHz**.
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
hashes. `SHA256SUMS.txt` checks the three download archives. The linked CI run must
pass all three native build/test jobs, both macOS AU validations and architecture
checks, the camera classifier/bridge checks, and Linux VST3 pluginval before
this prerelease is published. Automated bridge and classifier checks do not
establish physical-camera recognition quality or compatibility with every DAW.
