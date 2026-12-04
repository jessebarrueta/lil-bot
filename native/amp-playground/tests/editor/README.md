# Optional focused editor checks

`../EditorTests.cpp` exercises the actual JUCE editor in a small host window.
It has 114 shortcut assertions plus a construction/showing focus assertion.
It covers top-row 0–5 and JUCE numeric-keypad 0–5 events, held-key suppression,
release and focus rearming, modifiers, host focus, slider/text/combo exclusions,
child-component key bubbling, the shortcut toggle, and a camera-command/Store
race without waiting for the editor timer.

This runner is separate from the production CMake entry point and release CI.
It links the selected product and inherits its compilation definitions using the
same pattern as the existing processor test targets. Build dependencies and the
pinned JUCE version are the same as the native plug-in build.

From the repository root, with Ninja installed:

```sh
cmake -S native/amp-playground/tests/editor -B build/amp-editor-live -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DAMP_EDITOR_VARIANT=Live
cmake --build build/amp-editor-live --target AmpEditorTests --parallel 2
xvfb-run -a build/amp-editor-live/AmpEditorTests
```

The last command is for headless Linux and requires Xvfb. On a desktop, run
`build/amp-editor-live/AmpEditorTests` directly. For Studio, configure another
build directory with `-DAMP_EDITOR_VARIANT=Studio`. An existing JUCE checkout
can be supplied with `-DAMP_JUCE_SOURCE_DIR=/absolute/path/to/JUCE`.
With a multi-configuration generator, build with `--config Release` and run
the executable in that configuration directory.

The same focused checks passed in the screenshot fixture for both Live and Studio
against the compiled alpha.2 shared libraries in a real JUCE/X11 window under
Xvfb; this standalone runner preserves those assertions. It sends JUCE key
events; it does not simulate a physical NumLock switch or establish behavior in
every DAW. It neither requests camera permission nor starts the companion.
Camera transport and browser controller checks are separate tests.
