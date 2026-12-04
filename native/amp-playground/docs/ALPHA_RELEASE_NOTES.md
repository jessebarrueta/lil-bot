# Amp Playground 0.1.0-alpha.1

The first native alpha includes **Amp Playground Live** and **Amp Playground
Studio**, with two amp/effects chains, host automation, saved plug-in state,
factory sounds, and the monophonic guitar synth.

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
checks, and Linux VST3 pluginval before this prerelease is published.
