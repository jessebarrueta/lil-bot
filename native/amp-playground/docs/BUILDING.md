# Build and package Amp Playground

## Requirements and dependency pin

- A C++17 compiler: Xcode/Apple Clang on macOS, Visual Studio 2022 or newer on
  Windows, or a supported GCC/Clang toolchain on Linux.
- CMake 3.22 or newer and a native build tool (Make, Ninja, or Visual Studio).
- Python 3.9 or newer for the portable packaging script.
- Node.js 18 or newer to restore and verify the embedded camera WASM during
  plug-in configuration. Installed plug-ins do not require Node.js.
- JUCE **9.0.6**, commit `654bdbc7a9db0dae90849b44abe91f339e9f0768`.

CMake downloads an immutable JUCE archive and checks SHA-256
`152ac7a137bf738454ee49309ae969d0ae3abdeef7ebf1fb0c479c1f9ccc39b9`.
To reuse an existing checkout, set `-DAMP_JUCE_SOURCE_DIR=/path/to/JUCE`.
Use the same pinned release for reproducible results. See
[THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md) for licensing.

The project builds two distinct plug-ins, with different stable identifiers:

| Product | AU subtype | Manufacturer | Mode |
| --- | --- | --- | --- |
| Amp Playground Live | `AmLv` | `EnBr` | No spectral pitch buffering |
| Amp Playground Studio | `AmSt` | `EnBr` | Fixed spectral-pitch/correction alignment |

Both are audio effects. The DAW supplies input audio; normal audio processing
needs no MIDI track, camera, browser, or account. The optional gesture feature
opens a local companion in the user's browser and requests camera access there.

## Published alpha download targets

| Download | Architecture and runtime |
| --- | --- |
| macOS AU and VST3 | Universal `arm64` + `x86_64`, deployment target macOS 11.0 or newer |
| Windows VST3 | `x86_64`, Windows 10 or 11; Microsoft Visual C++ v14 x64 runtime |
| Linux VST3 | `x86_64`, built and tested on Ubuntu 24.04 |

The current Linux CI modules require GLIBC 2.38 and GLIBCXX 3.4.32, plus
fontconfig/freetype and the JUCE desktop runtime dependencies. Older Linux
distributions may need a build from source. The Windows modules import the
Microsoft C++ runtime; use Microsoft's
[supported x64 Redistributable](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist)
if it is not already installed. These targets describe the packaged builds,
not a compatibility test of every supported operating system or DAW.

## macOS: universal Audio Units and VST3

Install Xcode or its Command Line Tools, CMake, and Node.js. From this directory:

```sh
bash scripts/build-macos.sh
bash scripts/install-macos.sh build-macos
```

The build script targets both `arm64` and `x86_64` with minimum macOS 11.0.
The installer copies both products into the current user's plug-in directories:

- Audio Units: `~/Library/Audio/Plug-Ins/Components`
- VST3: `~/Library/Audio/Plug-Ins/VST3`

It retains existing plug-ins in dated backups under
`~/Library/Application Support/Enormous Brain/Amp Playground/Backups`.
It does not require administrator privileges or change macOS security settings.
Quit your DAW before installing or replacing a build. Reopen it afterward.

Validate the installed Audio Units:

```sh
auval -v aufx AmLv EnBr
auval -v aufx AmSt EnBr
```

Then test each in Logic's Plug-in Manager and on a real audio track. Passing
`auval` does not measure physical monitoring latency or establish listening
quality. Ordinary CI builds are development binaries; Developer ID signing and
notarization require the configured distribution credentials. See
[macOS distribution and Logic troubleshooting](MACOS_DISTRIBUTION.md) for
the one-time signing setup, package verification, and installation diagnostics.

AU and VST3 development bundles are explicitly sealed after linking and final
resource generation, since copying plug-ins after build is disabled. Ad-hoc sealing establishes bundle integrity;
it does not provide Developer ID trust or notarization. The installer verifies
all four source bundles before replacing any installed copy.

## Linux: VST3

Install the development packages with your distribution's package manager.
For Debian/Ubuntu:

```sh
sudo apt-get install cmake ninja-build g++ pkg-config nodejs libasound2-dev \
  libfontconfig1-dev libfreetype-dev libx11-dev libxcomposite-dev \
  libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev \
  libxrender-dev libxi-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

The VST3 bundles are in
`build/AmpPlayground{Live,Studio}_artefacts/Release/VST3/`. Copy each complete
`.vst3` directory into `~/.vst3/` if your host scans that user location.
Linux binaries cannot be loaded by macOS or Windows hosts.

JUCE's browser, curl, and JACK integrations are disabled. The native editor
does not embed WebKit or another browser engine. Only the optional camera
companion opens the user's existing system browser. On headless CI, use `xvfb-run -a`
for tests or validators that create editor windows.

## Windows: VST3

Install Visual Studio with the C++ desktop workload, CMake, and Node.js:

```sh
cmake -S . -B build -A x64
cmake --build build --config Release --parallel 4
ctest --test-dir build -C Release --output-on-failure
```

Use a user-scanned VST3 location supported by your DAW, or install the complete
bundle into the standard shared VST3 folder when you choose to do so. The
repository does not silently install into a system folder.

## Core-only tests

The DSP library has no JUCE dependency. To build just the core and its tests:

```sh
cmake -S . -B build-core -DAMP_BUILD_PLUGINS=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-core --parallel 4
ctest --test-dir build-core --output-on-failure
```

## Preset file and editor checks

A normal plug-in test build registers five CTest suites: the core, both native
wrappers, the camera bridge, and `AmpPresetFileTests`. The codec test target
links the common core and JUCE core directly, without creating a plug-in
editor. The portable contract is documented in [PRESET_FILES.md](PRESET_FILES.md).

From the repository root, after compiling the native targets:

```sh
node --test scripts/amp-*.test.mjs native/amp-playground/companion/app.test.mjs
node scripts/amp-preset-interop.mjs --native build/amp/AmpPresetFileTests
```

For a Visual Studio build, pass
`--native build/amp/Release/AmpPresetFileTests.exe`. The interoperability
script exercises actual JSON files through both JavaScript and C++ codecs;
its executable path must point to the just-built test binary.

Set `-DAMP_BUILD_EDITOR_TESTS=ON` to build both products' real desktop
interaction suites. With `AMP_BUILD_TESTS=ON`, CTest then registers seven
suites. The editor checks require a display; Linux CI runs them under Xvfb.
The option is off by default so ordinary codec/core validation does not
require a desktop editor session.

## Packages and continuous integration

Build from the complete repository checkout. The native build reuses
`dist/amps/playground/camera.js`, `dist/vendor/mediapipe/`, and the compressed
WASM in `vendor-cache/mediapipe/`. CMake runs the existing
`scripts/prepare-amp-runtime.mjs`, checks the four runtime/model assets against
their committed manifest, and embeds them with the companion HTML/CSS/JS in
the shared `AmpCameraAssets` static target. The generated header is
`AmpCameraAssets.h`, namespace `AmpCameraAssets`; the service obtains bytes
using `getNamedResource(name, size)`. No asset extraction or external camera
server installation is needed at runtime.
The repository's scoped `.gitattributes` preserves vendored bytes and companion
line endings so a Windows checkout cannot invalidate the reviewed asset hashes.

The companion listener binds only to IPv4 loopback, and gesture commands are
delivered on the plug-in's message thread. The browser handles camera
permission; the DAW receives control events rather than video frames. The
plug-in does not add native camera access or modify the host's entitlements.
JUCE's existing AU resource declarations are retained. A host that prohibits
local listeners may reject companion startup; the native controls remain
available and the connection error is reported in the editor.

The companion connects its manual controls independently of the optional
camera module. **Retry connection** explicitly retries a failed connection;
the page reports why camera controls are disabled. The camera module loads
only after **Enable camera**, and a successful reconnect never starts capture.

```sh
python3 scripts/package.py build --output-dir packages
```

For an externally supplied JUCE checkout, append
`--juce-source /path/to/JUCE`. On macOS use `build-macos` as the build directory.
Packaging preserves bundle directories, symlinks, and executable file modes,
and includes `LICENSE_ALPHA.md`, the README, release/build/validation notes,
`docs/PRESET_FILES.md`, and the JUCE, VST3, and MediaPipe notices. The macOS package also includes the user-scope
install script.

Each package contains `BuildManifest.json` with the product version, platform,
source commit (`GITHUB_SHA` in CI, otherwise the local Git HEAD), pinned JUCE
commit, and SHA-256 and size of each plug-in module. The camera companion
section records the MediaPipe version, runtime/model hashes, and classifier
hash. `sourceDirty` records tracked or untracked changes to this native
project's source, its workflow, shared browser playground/runtime inputs,
the browser amp test suites, and the cross-language preset check;
unrelated repository files and ignored build outputs do not affect that flag.
If packaging a source archive without Git metadata, unavailable revision/dirty
fields are `null`. Base provenance identifies the binaries. On macOS, the
additional `macOSDistribution` fields record the checked signature type,
notarization/stapling results when required, and archive round-trip verification.
Use the matching workflow evidence to assess those results; the manifest does
not establish listening quality, Logic compatibility, or physical latency.

The repository workflow `.github/workflows/amp-native.yml` builds Linux VST3,
Windows VST3, and macOS universal AU/VST3. It runs the five native suites,
all browser amp tests and camera companion tests, and real JavaScript/C++
preset interoperability on all three systems. Linux additionally enables
the two editor suites and runs pinned pluginval v1.0.4. macOS runs `auval`
and checks both architectures before packages are uploaded. A workflow definition is not evidence that a platform build passed;
check the corresponding run and logs.

On the disposable macOS CI runner, the workflow checks the installed bundle
metadata and both architectures, refreshes that runner user's Audio Unit
registrar, and waits up to 15 discovery attempts for the new components. Both
`auval` runs remain hard gates; failed validation is not retried or ignored.
The pre-install CTest command excludes the `installed-au` label. After packaging,
CI extracts and installs the ZIP, then runs `AmpAUViewTests` with that label to
instantiate and render the actual Live/Studio Cocoa factories in mono and stereo.
The user installer does not reset caches or change security settings.

The public alpha release job runs only after all three build jobs succeed, for
a push to `feat/amp-native-plugin` whose head commit includes `[publish-alpha]`.
It verifies each downloaded package's source commit, clean source flag, JUCE
pin, module hashes, and matching alpha licence/notices and preset-format
documentation before naming the downloads
`Amp_Playground_0.1.0-alpha.8_{macOS,Windows,Linux}.zip`. The internal plug-in
version remains `0.1.0`. The release includes `SHA256SUMS.txt` and links its exact
source revision and validation run. Public Mac packages must also have
verified Developer ID signing, accepted notarization, stapled tickets, and
archive round-trip evidence; unsigned development artifacts cannot be published
through this gate. Its built-in GitHub token is scoped to the
release job; an existing tag for another commit is never moved or overwritten.

Alpha.4 added the `tone.mode` host parameter after the 64 previously released
parameters. Their IDs, indices, ranges and AU version hints remain unchanged;
the new parameter uses its own newer AU version hint. The numeric product
version and intermediate package roots stay `0.1.0`, while the public archive
names and notices identify `0.1.0-alpha.8`. New portable files use format
version 3; version 1 and 2 imports remain supported. See
[PRESET_FILES.md](PRESET_FILES.md) for the parameter contract and migration.
Alpha.5 retains those 65 host parameters and the same sound/session formats.
Its changes address macOS bundle sealing, signed distribution, installer
diagnostics, and validation of actual Audio Unit editors after ZIP extraction.
Alpha.6 retains that contract and the same signing gates. It adds native
stage drag/drop with the existing Earlier/Later controls, plus explicit
companion connection retry and on-demand camera-module loading. A valid drop
commits one route change; cancelled or stale drags commit none. See
[VALIDATION.md](VALIDATION.md) for candidate checks and recorded release evidence.

Alpha.7 appends 30 correction parameters at zero-based indices 65–94 with
AU version hint 3. The prior 65 indices, IDs, ranges, and hints are unchanged.
Each side has enable, amount, retune speed, and 12 Boolean allowed-note
parameters. All notes default enabled and the effect defaults off, including
when older DAW state or format 1/2 files are restored. Format 3 requires all
93 portable musical parameters; earlier readers reject it rather than lose
correction settings. Studio integrates monophonic correction into its existing
Pitch stage and buffer; Live's fixed latency remains zero. No build-time
dependency or additional stage identifier is introduced.

## Official references

- [JUCE CMake API](https://github.com/juce-framework/JUCE/blob/9.0.6/docs/CMake%20API.md)
- [JUCE Linux dependencies](https://github.com/juce-framework/JUCE/blob/9.0.6/docs/Linux%20Dependencies.md)
- [JUCE 9.0.6 release](https://github.com/juce-framework/JUCE/releases/tag/9.0.6)
- [pluginval](https://github.com/Tracktion/pluginval/releases/tag/v1.0.4)
- [Apple Audio Unit validation tutorial](https://developer.apple.com/library/archive/documentation/MusicAudio/Conceptual/AudioUnitProgrammingGuide/Tutorial-BuildingASimpleEffectUnitWithAGenericView/Tutorial-BuildingASimpleEffectUnitWithAGenericView.html)
- [Apple plug-in entitlement inheritance](https://developer.apple.com/documentation/security/hardened-runtime)
- [Apple Audio Component resource declarations](https://developer.apple.com/library/archive/technotes/tn2247/_index.html)
- [W3C loopback secure-context rules](https://www.w3.org/TR/secure-contexts/)
