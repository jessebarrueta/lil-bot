# Amp Playground 0.1.0-alpha.6

**ALPHA / PRE-RELEASE**

## New in alpha.6

- **Drag to reorder your signal chain.** Move any of the eight stages using
  its drag handle and insertion marker. **Earlier / Later** remain available.
  The order changes once when you drop; dropping outside the strip or pressing
  **Escape** cancels. Changing the active preset or route also cancels a
  pending drag, so it cannot overwrite a different sound.
- **Fixed camera companion launch links.** The plug-in preserves the session
  link needed to connect, and the companion accepts the previously encoded
  form. This fixes the confirmed launch-link error behind the disabled camera
  control. Close older companion tabs and reopen from the updated plug-in.
- **Clearer camera connection controls.** The companion explains why
  **Enable camera** is unavailable and offers **Retry connection** after a
  failed connection. Reopen the companion from the plug-in if its session
  has ended.
- **Camera loading is optional.** Manual controls connect without waiting
  for the camera module. The module loads only after **Enable camera**;
  opening the companion or retrying its connection never starts capture.

The five editable preset tabs, Single/Blend modes, saved sound files and host
parameter IDs are unchanged. See **docs/VALIDATION.md** for the candidate's
current checks; alpha.5's results do not validate this new source revision.

The public macOS package is gated on Developer ID signing, accepted Apple
notarization, stapled tickets, and verification of the extracted archive.
Publication requires the matching source revision to pass every platform's
build and validation checks; the release links that revision and workflow run.

## macOS installation fixes retained from alpha.5

Alpha.5 addressed the bundle-integrity gaps found after the alpha.4
download was installed on a Mac. Both Audio Units and VST3 bundles are now
sealed after their resources and manifests are complete. Installation rejects
an incomplete or damaged bundle before replacing any installed copy.

- Public macOS publication requires a **Developer ID Application signature**,
  an **Accepted** Apple notarization result, and a valid stapled ticket for
  every Live/Studio AU and VST3 bundle. The final ZIP is extracted and its
  signatures, tickets, and executable hashes are checked again.
- The installer distinguishes signature integrity, developer trust, and download
  quarantine. `bash install-macos.sh --diagnose` provides a read-only report.
  Existing plug-ins are still backed up. The installer does not remove
  quarantine, alter Gatekeeper/SIP, reset other plug-ins, or repair signatures
  on a user's installed copy.
- The macOS host test installs the extracted package and loads the actual
  Live and Studio **Audio Unit Cocoa editors**, in mono and stereo. It checks
  view creation, drawing, and the initialization lifecycle, and saves native
  screenshots in the validation artifact. This closes a gap left by the
  previous Linux editor checks and `auval` alone.
- Logic's separate **Lower Security Settings** prompt can still appear because
  the AU is not declared sandbox-safe. Its optional camera companion uses a
  local listener. Developer ID signing and notarization do not change that
  host permission. See **docs/MACOS_DISTRIBUTION.md**.
- The camera companion shows the current alpha version in its header and
  footer. Its previously stale label did not identify the native build reliably.

The published alpha.5 passed its matching three-platform CI run, including
signed and notarized macOS packaging and installed AU editor checks. Jesse
subsequently reported no installation errors and showed the full Live editor
in Logic. That confirms his alpha.5 installation/editor outcome; it does not
establish the original blank window's cause or physical-camera recognition.
The later disabled-camera report was traced to the companion launch link and
is addressed in alpha.6. See **docs/VALIDATION.md** for the diagnosis and
recorded source revisions and workflow runs.

## Presets and controls retained from alpha.4

The **five preset slots remain editable tabs**, each with a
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
- Portable `.amp-preset.json` sounds and `.amp-bank.json` banks export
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

The two native products retain their existing DSP modes. All **65 host
parameter IDs and indices** remain unchanged from alpha.4, including its
appended `tone.mode` parameter. There are still 63 portable parameters;
alpha.4 format version 2 files and DAW sessions remain compatible:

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
The macOS package includes a user-scope installer with backups. Local and CI
development builds can retain ad-hoc signatures, but cannot pass the public
macOS release gate. Windows and Linux packages remain development builds;
the macOS signing and notarization requirements do not imply Windows signing.

Each ZIP includes `BuildManifest.json` with the exact source revision and binary
hashes. `SHA256SUMS.txt` checks the three download archives. Before publication,
the matching CI run must pass all three native build/test jobs, browser and
companion tests, actual JavaScript/C++ preset round trips, both Linux editor
suites, both macOS AU validations and architecture checks, the extracted-package
AU Cocoa editor test, and Linux VST3 pluginval. The macOS package must also pass
the Developer ID, notarization, stapling, and archive verification gates above.
Automated tests do not establish physical-camera recognition
quality, real monitoring response, or compatibility with every DAW.
