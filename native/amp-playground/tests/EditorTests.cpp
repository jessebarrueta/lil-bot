// Optional real JUCE editor event checks. See tests/editor/README.md.
#include "PluginProcessor.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_graphics/juce_graphics.h>
#include <iostream>
#include <memory>
#include <cmath>
#include <stdexcept>
#include <algorithm>
#include <atomic>

template<class T>
static T* find(juce::Component& root, const juce::String& title) {
    if (auto* match = dynamic_cast<T*>(&root)) if (root.getTitle() == title) return match;
    for (auto* child : root.getChildren()) if (auto* result = find<T>(*child, title)) return result;
    return nullptr;
}
static int checkCount = 0;
static void check(bool ok, const char* message) { ++checkCount; if (!ok) throw std::runtime_error(message); }

static juce::TextButton* textButton(juce::Component& root, const juce::String& text) {
    for (auto* child : root.getChildren()) {
        if (auto* button = dynamic_cast<juce::TextButton*>(child)) if (button->getButtonText() == text) return button;
        if (auto* result = textButton(*child, text)) return result;
    }
    return nullptr;
}

static juce::Button* slotButton(juce::Component& root, int number) {
    for (auto* child : root.getChildren())
        if (auto* button = dynamic_cast<juce::Button*>(child)) if (button->getName() == "Slot " + juce::String(number)) return button;
    return nullptr;
}

static void selectPage(juce::Component& editor, const char* title) {
    auto* button = textButton(editor, title);
    check(button && button->onClick, "Page button missing");
    button->onClick();
}

static void verifyKeys(AmpAudioProcessor& processor, juce::AudioProcessorEditor& editor, juce::Component& hostControl) {
    const auto firstCheck = checkCount;
    auto* peer = editor.getPeer();
    check(peer != nullptr, "Editor has no peer for focus/key integration checks");
    auto key = [&](int code, int modifiers = 0) { return peer->handleKeyPress(juce::KeyPress(code, juce::ModifierKeys(modifiers), code >= '0' && code <= '9' ? (juce::juce_wchar)code : 0)); };
    auto release = [&] { peer->handleKeyUpOrDown(false); };
    auto serial = [&] { return processor.getPerformanceCommandSerial(); };
    auto clean = [&] { return processor.parameters.getRawParameterValue("effects.bypass")->load() > 0.5f; };
    auto expectControl = [&](int code, int command) {
        editor.grabKeyboardFocus();
        check(editor.hasKeyboardFocus(false), "Could not focus editor");
        const auto before = serial();
        check(key(code), "Performance key was not consumed");
        check(serial() == before + 1, "Performance key did not apply exactly once");
        check(command == 0 ? clean() : !clean() && processor.getSelectedSlot() == command - 1, "Performance key applied wrong sound");
        check(key(code), "Held performance key was not consumed");
        check(serial() == before + 1, "Held key repeated a performance command");
        release();
        check(key(code) && serial() == before + 2, "Key release failed to rearm performance command");
        release();
    };
    for (int i = 0; i <= 5; ++i) expectControl('0' + i, i);
    const int numpad[] { juce::KeyPress::numberPad0, juce::KeyPress::numberPad1, juce::KeyPress::numberPad2,
                         juce::KeyPress::numberPad3, juce::KeyPress::numberPad4, juce::KeyPress::numberPad5 };
    for (int i = 0; i <= 5; ++i) expectControl(numpad[i], i);
    for (auto modifier : { juce::ModifierKeys::shiftModifier, juce::ModifierKeys::ctrlModifier,
                           juce::ModifierKeys::altModifier, juce::ModifierKeys::commandModifier }) {
        const auto before = serial(); key('1', modifier); release();
        check(serial() == before, "Modified number key triggered a performance command");
    }
    hostControl.grabKeyboardFocus();
    check(hostControl.hasKeyboardFocus(false), "Could not focus host control");
    auto before = serial(); key('2'); release();
    check(serial() == before, "Unfocused plug-in intercepted a host key");
    editor.grabKeyboardFocus();
    before = serial(); check(key('1'), "Could not prime held-key focus check");
    hostControl.grabKeyboardFocus();
    editor.grabKeyboardFocus();
    check(key('1') && serial() == before + 2, "Focus loss did not reset held-key suppression immediately");
    release();

    selectPage(editor, "Effects");
    auto* drive = find<juce::Slider>(editor, "A Drive");
    check(drive != nullptr, "Drive control missing");
    drive->grabKeyboardFocus();
    check(drive->hasKeyboardFocus(true), "Could not focus slider");
    before = serial(); key('3'); release();
    check(serial() == before, "Slider number entry triggered a performance command");
    drive->showTextBox();
    check(dynamic_cast<juce::TextEditor*>(juce::Component::getCurrentlyFocusedComponent()) != nullptr, "Slider textbox did not receive focus");
    before = serial(); key('4'); release();
    check(serial() == before, "Slider text entry triggered a performance command");
    drive->hideTextBox(true);

    selectPage(editor, "Synth voice");
    auto* wave = find<juce::ComboBox>(editor, "A Osc 1 wave");
    check(wave != nullptr, "Waveform combo missing");
    wave->grabKeyboardFocus();
    check(wave->hasKeyboardFocus(true), "Could not focus combo box");
    before = serial(); key('5'); release();
    check(serial() == before, "Combo entry triggered a performance command");
    auto* child = slotButton(editor, 2);
    check(child != nullptr, "Slot button missing");
    child->grabKeyboardFocus();
    before = serial(); check(key('3'), "Child-focused number key did not bubble to editor"); release();
    check(serial() == before + 1 && processor.getSelectedSlot() == 2, "Child-focused shortcut applied wrong slot");

    selectPage(editor, "Camera / keys");
    auto* toggle = textButton(editor, "Shortcuts on");
    check(toggle != nullptr && toggle->getToggleState(), "Keyboard shortcuts should default on");
    toggle->setToggleState(false, juce::dontSendNotification); toggle->onClick();
    editor.grabKeyboardFocus(); before = serial(); key('1'); release();
    check(serial() == before, "Disabled keyboard shortcuts still applied a command");
    toggle->setToggleState(true, juce::dontSendNotification); toggle->onClick();

    processor.recallSlot(0);
    const auto originalName = processor.getSlotName(0);
    const auto originalDrive = processor.parameters.getRawParameterValue("a.drive")->load();
    auto* store = textButton(editor, "Store");
    check(store && store->onClick, "Store button missing");
    store->onClick();
    check(store->getButtonText() == "Cancel", "Store mode did not arm");
    check(processor.applyPerformanceControl(2), "Simulated camera recall was rejected");
    // Deliberately no timer pump: slot clicks must cancel stale Store mode immediately.
    auto* firstSlot = slotButton(editor, 1);
    firstSlot->onClick();
    check(store->getButtonText() == "Store", "Camera command failed to cancel armed Store before a click");
    check(processor.getSlotName(0) == originalName
        && std::abs(processor.parameters.getRawParameterValue("a.drive")->load() - originalDrive) < 0.00001f,
        "Camera command caused an unintended slot overwrite");
    editor.grabKeyboardFocus();
    std::cout << "PASS: top-row 0-5, numpad 0-5, hold suppression/release, modifiers, host focus, slider/text/combo exclusion, child key bubbling, shortcut toggle, Store race cancellation (" << checkCount - firstCheck << " assertions)\n";
}

static void verifyPresets(AmpAudioProcessor& processor, juce::AudioProcessorEditor& editor) {
    const auto firstCheck = checkCount;
    selectPage(editor, "Presets");
    auto* soundName = find<juce::TextEditor>(editor, "Sound file name");
    auto* bankName = find<juce::TextEditor>(editor, "Performance bank name");
    auto* soundStatus = find<juce::Label>(editor, "Sound file status");
    auto* bankStatus = find<juce::Label>(editor, "Bank file status");
    check(soundName && bankName && soundStatus && bankStatus, "Preset fields or status labels are missing");
    check(soundName->isVisible() && bankName->isVisible(), "Presets tab did not show its name fields");
    auto* rename = textButton(editor, "Rename current");
    auto* exportSound = textButton(editor, "Export sound...");
    auto* importSound = textButton(editor, "Import sound...");
    auto* exportBank = textButton(editor, "Export bank...");
    auto* importBank = textButton(editor, "Import bank...");
    auto* diagnostic = textButton(editor, "Copy diagnostic report");
    check(rename && exportSound && importSound && exportBank && importBank && diagnostic, "Preset file actions are missing");
    for (auto* button : { rename, exportSound, importSound, exportBank, importBank, diagnostic })
        check(button->isVisible() && button->isEnabled() && button->onClick, "Preset action is not available");

    editor.setSize(880, 680);
    for (auto* component : std::initializer_list<juce::Component*> {
            soundName, bankName, soundStatus, bankStatus, rename, exportSound, importSound, exportBank, importBank, diagnostic }) {
        check(component->getWidth() > 0 && component->getHeight() > 0
            && editor.getLocalBounds().contains(component->getBounds()), "Preset controls overflow the minimum editor size");
    }
    check(!soundName->getBounds().intersects(rename->getBounds())
        && !exportSound->getBounds().intersects(importSound->getBounds())
        && !exportBank->getBounds().intersects(importBank->getBounds())
        && !bankStatus->getBounds().intersects(diagnostic->getBounds()), "Preset controls overlap at minimum size");
    auto* peer = editor.getPeer();
    check(peer != nullptr, "Preset input test has no peer");
    for (auto* field : { soundName, bankName }) {
        field->grabKeyboardFocus();
        check(field->hasKeyboardFocus(true), "Preset name field could not receive focus");
        const auto serial = processor.getPerformanceCommandSerial();
        peer->handleKeyPress(juce::KeyPress('1', juce::ModifierKeys(), '1'));
        peer->handleKeyUpOrDown(false);
        peer->handleKeyPress(juce::KeyPress(juce::KeyPress::numberPad2, juce::ModifierKeys(), '2'));
        peer->handleKeyUpOrDown(false);
        check(processor.getPerformanceCommandSerial() == serial, "Typing a preset name recalled a performance slot");
    }

    juce::MemoryBlock beforeExport, afterExport;
    processor.getStateInformation(beforeExport);
    soundName->setText("", false);
    exportSound->onClick();
    check(soundStatus->getText().isNotEmpty(), "Invalid sound name did not display an export error");
    bankName->setText("", false);
    exportBank->onClick();
    check(bankStatus->getText().isNotEmpty(), "Invalid bank name did not display an export error");
    processor.getStateInformation(afterExport);
    check(beforeExport == afterExport, "Rejected export changed the current sound or bank");
    for (auto* button : { exportSound, importSound, exportBank, importBank })
        check(button->isEnabled(), "Rejected export left a file dialog in flight");

    std::array<float, amp::parameterCount> beforeRename;
    for (std::size_t i = 0; i < amp::parameterCount; ++i)
        beforeRename[i] = processor.parameters.getRawParameterValue(amp::parameterSpecs()[i].id)->load();
    const auto editingSlot = processor.getEditingSlot();
    const auto originalRoute = processor.getStageOrder();
    auto* store = textButton(editor, "Store");
    check(store && store->onClick, "Store button missing before explicit rename");
    store->onClick();
    check(store->getButtonText() == "Cancel", "Store did not arm before explicit rename");
    soundName->setText("Stage 123", false);
    const auto beforeSerial = processor.getPerformanceCommandSerial();
    rename->onClick();
    check(processor.getPresetName() == "Stage 123" && processor.getPerformanceCommandSerial() == beforeSerial + 1,
          "Rename current did not name the sound");
    check(store->getButtonText() == "Store" && (editingSlot < 0 || processor.getSlotName(editingSlot) == "Stage 123"),
          "Explicit rename left Store armed or failed to rename the editing tab");
    check(processor.getStageOrder() == originalRoute, "Rename current changed the signal route");
    for (std::size_t i = 0; i < amp::parameterCount; ++i)
        check(processor.parameters.getRawParameterValue(amp::parameterSpecs()[i].id)->load() == beforeRename[i],
              "Rename current changed an audio parameter");
    diagnostic->onClick();
    const auto report = juce::SystemClipboard::getTextFromClipboard();
    check(report.contains("Amp Playground diagnostic report") && report.contains("0.1.0-alpha.8")
        && report.contains("Maximum block: 64 samples"), "Diagnostic action did not copy the native report");
    check(!report.contains("Stage 123") && !report.contains("http://") && !report.contains("token"),
          "Diagnostic clipboard report exposed sound or session details");
    selectPage(editor, "Effects");
    check(!soundName->isVisible() && !bankName->isVisible() && !diagnostic->isVisible(), "Preset controls remained on an effects page");
    selectPage(editor, "Presets");
    check(soundName->isVisible() && soundName->getText() == "Stage 123", "Presets page lost its current sound name");
    editor.setSize(1000, 760);
    editor.grabKeyboardFocus();
    std::cout << "PASS: Presets page, minimum layout, numeric name entry, export rejection, explicit rename/Store cancellation and diagnostic clipboard ("
              << checkCount - firstCheck << " assertions)\n";
}

static void saveEditorImage(AmpAudioProcessor& processor, juce::AudioProcessorEditor& editor, const char* mode) {
    const auto directory = juce::File::getCurrentWorkingDirectory().getChildFile("validation");
    check(directory.createDirectory().wasOk(), "Could not create editor snapshot directory");
    const auto name = juce::String("amp-playground-") + (processor.isStudio() ? "studio-" : "live-") + mode + ".png";
    const auto file = directory.getChildFile(name);
    file.deleteFile(); // Re-running the fixture must replace, not append, a PNG.
    auto stream = file.createOutputStream();
    check(stream && stream->openedOk(), "Could not open editor snapshot output");
    const auto snapshot = editor.createComponentSnapshot(editor.getLocalBounds(), true, 1.5f);
    juce::PNGImageFormat png;
    check(png.writeImageToStream(snapshot, *stream), "Could not write editor snapshot");
}

static void verifyPresetTabs(AmpAudioProcessor& processor, juce::AudioProcessorEditor& editor) {
    const auto firstCheck = checkCount;
    selectPage(editor, "Effects");
    auto* first = slotButton(editor, 1);
    auto* second = slotButton(editor, 2);
    auto* single = textButton(editor, "Single");
    auto* blend = textButton(editor, "Blend");
    auto* morph = find<juce::Slider>(editor, "Morph between Tone A and Tone B");
    auto* driveA = find<juce::Slider>(editor, "A Drive");
    auto* driveB = find<juce::Slider>(editor, "B Drive");
    check(first && second && single && blend && morph && driveA && driveB, "Preset tab controls missing");
    auto value = [&](const char* id) { return processor.parameters.getRawParameterValue(id)->load(); };
    auto automate = [&](const char* id, float v) {
        auto* parameter = processor.parameters.getParameter(id);
        parameter->setValueNotifyingHost(parameter->convertTo0to1(v));
    };
    auto near = [](float a, float b) { return std::abs(a - b) < 0.00001f; };

    first->onClick();
    blend->onClick();
    driveA->setValue(0.73, juce::sendNotificationSync);
    driveB->setValue(0.81, juce::sendNotificationSync);
    morph->setValue(0.42, juce::sendNotificationSync);
    single->onClick();
    check(processor.getEditingSlot() == 0 && first->getToggleState(), "Editing a preset deselected its tab");
    check(near(value("tone.mode"), 0.f) && single->getToggleState(), "Single mode was not selected");
    check(driveA->isShowing() && !driveB->isShowing() && !morph->isShowing(), "Single mode exposed the hidden chain or Morph");
    check(near(value("morph"), 0.42f) && near(value("b.drive"), 0.81f), "Single mode erased the retained blend settings");

    // Parameter attachments must paint host automation without saving it into a tab.
    automate("morph", 0.98f);
    automate("b.drive", 0.12f);
    automate("a.drive", 0.19f);
    check(near((float)driveA->getValue(), 0.19f), "The editor did not display host automation");
    second->onClick();
    first->onClick();
    check(near(value("a.drive"), 0.73f) && near(value("b.drive"), 0.81f) && near(value("morph"), 0.42f),
          "Host automation overwrote the saved preset tab");
    check(near(value("tone.mode"), 0.f) && single->getToggleState(), "Preset recall lost Single mode");
    // Editing one field while others are automated must save only that field.
    automate("b.drive", 0.24f);
    driveA->setValue(0.62, juce::sendNotificationSync);
    second->onClick();
    first->onClick();
    check(near(value("a.drive"), 0.62f) && near(value("b.drive"), 0.81f),
          "A user edit also captured an unrelated automated field");

    selectPage(editor, "Synth voice");
    auto* wave = find<juce::ComboBox>(editor, "A Osc 1 wave");
    auto* synth = find<juce::ToggleButton>(editor, "A Synth enabled");
    check(wave && synth && synth->onClick, "Choice/toggle controls missing for preset edits");
    wave->setSelectedItemIndex(3, juce::sendNotificationSync);
    synth->setToggleState(true, juce::dontSendNotification);
    synth->onClick();
    automate("a.synth.wave", 1.f);
    automate("a.synth.enabled", 0.f);
    check(wave->getSelectedItemIndex() == 1 && !synth->getToggleState(), "Choice/toggle did not follow host updates");
    second->onClick();
    first->onClick();
    check(wave->getSelectedItemIndex() == 3 && synth->getToggleState(), "Host updates overwrote saved choice/toggle edits");
    selectPage(editor, "Effects");

    for (auto size : { juce::Point<int>(880, 680), juce::Point<int>(1000, 760) }) {
        editor.setSize(size.x, size.y);
        for (auto* component : std::initializer_list<juce::Component*> { first, second, single, blend, driveA })
            check(component->isShowing() && editor.getLocalBounds().contains(editor.getLocalArea(component, component->getLocalBounds())), "Single controls overflow the editor");
        check(first->getY() < single->getY() && single->getY() < driveA->getParentComponent()->getY(),
              "Preset tabs, mode and effect controls are not in the requested order");
        check(!single->getBounds().intersects(blend->getBounds()), "Single and Blend controls overlap");
    }
    saveEditorImage(processor, editor, "single");
    blend->onClick();
    check(driveA->isShowing() && driveB->isShowing() && morph->isShowing(), "Blend mode did not expose both chains and Morph");
    check(near(value("morph"), 0.42f) && near(value("b.drive"), 0.81f), "Blend did not restore its retained sound");
    editor.setSize(880, 680);
    for (auto* component : std::initializer_list<juce::Component*> { single, blend, morph, driveA, driveB })
        check(component->isShowing() && editor.getLocalBounds().contains(editor.getLocalArea(component, component->getLocalBounds())), "Blend controls overflow the minimum editor size");
    editor.setSize(1000, 760);
    saveEditorImage(processor, editor, "blend");

    // A restored detached sound, including after bank import, must remain intact
    // when its editor opens; an unselected tab is meaningful in this case.
    juce::String error, message;
    const auto bank = processor.exportPresetFile("Tab test bank", true, error);
    check(processor.importPresetFile(bank, true, message), "Could not set up bank replacement check");
    const auto before = value("a.drive");
    blend->onClick();
    check(processor.getEditingSlot() == -1 && !first->getToggleState() && near(value("a.drive"), before),
          "Bank import rebound its detached current sound to a new tab");
    std::cout << "PASS: five editable tabs, Single/Blend visibility and recall, retained B/Morph, direct-edit persistence, host automation isolation, minimum layouts and native editor images ("
              << checkCount - firstCheck << " assertions)\n";
}

static void verifyPitchCorrection(AmpAudioProcessor& processor, juce::AudioProcessorEditor& editor) {
    const auto firstCheck = checkCount;
    processor.recallFactoryPreset(0);
    processor.storeSlot(0);
    processor.storeSlot(1);
    auto* first = slotButton(editor, 1);
    auto* second = slotButton(editor, 2);
    first->onClick();
    textButton(editor, "Blend")->onClick();
    selectPage(editor, "Pitch / tune");
    auto* peer = editor.getPeer();
    check(peer != nullptr, "Pitch keyboard needs a native editor peer");
    auto value = [&](const char* id) { return processor.parameters.getRawParameterValue(id)->load(); };
    auto automate = [&](const char* id, float v) {
        auto* parameter = processor.parameters.getParameter(id);
        parameter->setValueNotifyingHost(parameter->convertTo0to1(v));
    };
    auto note = [&](int side, int pitchClass) {
        const auto& spec = amp::parameterSpecs()[amp::correctionNoteIndex(side, pitchClass)];
        auto* key = find<juce::ToggleButton>(editor, spec.name);
        check(key && key->onClick, "Allowed-note toggle is missing");
        return key;
    };
    auto mouseTime = juce::Time::currentTimeMillis();
    auto click = [&](juce::Button* button, bool pianoWhite = false) {
        check(button && button->isShowing() && button->isEnabled(), "Native click target is unavailable");
        const auto point = editor.getLocalPoint(button, juce::Point<float>((float)button->getWidth() * 0.5f,
            pianoWhite ? (float)button->getHeight() - 9.f : (float)button->getHeight() * 0.5f));
        check(editor.getComponentAt(point.toInt()) == button, "Allowed-note controls overlap another input");
        auto source = juce::Desktop::getInstance().getMainMouseSource();
        const auto screenPosition = editor.localPointToGlobal(point);
        source.setScreenPosition(screenPosition);
        check(source.getScreenPosition().getDistanceFrom(screenPosition) <= 1.5f, "Could not position the note-key mouse fixture");
        const auto withinPeer = peer->getComponent().getLocalPoint(&editor, point);
        for (auto modifiers : { 0, (int)juce::ModifierKeys::leftButtonModifier, 0 })
            peer->handleMouseEvent(juce::MouseInputSource::mouse, withinPeer, juce::ModifierKeys(modifiers), 0.f, 0.f, ++mouseTime);
    };
    auto* keyboardA = find<juce::Component>(editor, "A Allowed notes keyboard");
    auto* keyboardB = find<juce::Component>(editor, "B Allowed notes keyboard");
    auto* correctionView = find<juce::TextButton>(editor, "A Correction controls");
    auto* transposeView = find<juce::TextButton>(editor, "A Transpose controls");
    auto* allNotes = find<juce::TextButton>(editor, "A All notes");
    auto* summary = find<juce::Label>(editor, "A Allowed notes status");
    auto* enabled = find<juce::ToggleButton>(editor, "A Pitch correction");
    auto* amount = find<juce::Slider>(editor, "A Correction amount");
    auto* speed = find<juce::Slider>(editor, "A Retune speed");
    auto* mix = find<juce::Slider>(editor, "A Pitch mix");
    auto* transpose = find<juce::ToggleButton>(editor, "A Pitch enabled");
    check(keyboardA && keyboardB && correctionView && transposeView && allNotes && summary && enabled && amount && speed && mix && transpose,
          "Pitch correction controls or views are missing");
    check(keyboardA->isShowing() && keyboardB->isShowing() && correctionView->getToggleState(),
          "Pitch page did not open with both correction keyboards");
    check(!enabled->getToggleState() && !allNotes->isEnabled(), "Correction should start off with every note already allowed");
    for (int side = 0; side < 2; ++side)
        for (int pitchClass = 0; pitchClass < 12; ++pitchClass) {
            auto* key = note(side, pitchClass);
            check(key->getToggleState() && key->isShowing() && key->isEnabled() && key->getWantsKeyboardFocus(),
                  "A default pitch class is not enabled and keyboard accessible");
            check(key->getAccessibilityHandler() != nullptr, "A note key has no accessibility handler");
        }
    for (auto* component : std::initializer_list<juce::Component*> { enabled, amount, speed, mix })
        check(component->isShowing() && component->isEnabled() == processor.isStudio(),
              "Studio-only pitch processing controls have the wrong availability");
    check(speed->getTextFromValue(0.05) == "50 ms", "Retune speed did not display milliseconds");
    if (!processor.isStudio()) check(summary->getText().contains("Saved for Studio"), "Live suggests note choices are audible correction");

    struct ParameterChanges final : juce::AudioProcessorParameter::Listener {
        explicit ParameterChanges(juce::AudioProcessorParameter& p) : parameter(p) { parameter.addListener(this); }
        ~ParameterChanges() override { parameter.removeListener(this); }
        void parameterValueChanged(int, float) override { ++values; }
        void parameterGestureChanged(int, bool begin) override { begin ? ++starts : ++ends; }
        juce::AudioProcessorParameter& parameter;
        int values = 0, starts = 0, ends = 0;
    } noteChanges(*processor.parameters.getParameter("a.correction.note.c"));
    click(note(0, 0), true);
    click(note(0, 1));
    check(!note(0, 0)->getToggleState() && !note(0, 1)->getToggleState()
        && value("a.correction.note.c") == 0.f && value("a.correction.note.cs") == 0.f,
          "White and black keys did not disable their targets through native mouse input");
    check(noteChanges.values == 1 && noteChanges.starts == 1 && noteChanges.ends == 1,
          "A note click did not notify the host in exactly one complete gesture");
    check(note(1, 0)->getToggleState() && note(1, 1)->getToggleState() && processor.getEditingSlot() == 0,
          "Editing A notes changed B or detached the selected preset");
    check(summary->getText().contains("10 / 12") && allNotes->isEnabled(), "Note count/reset availability did not follow the edit");

    automate("a.correction.note.c", 1.f);
    automate("b.correction.note.d", 0.f);
    check(note(0, 0)->getToggleState() && !note(1, 2)->getToggleState(), "Note keys did not display host automation");
    click(note(0, 4), true);
    second->onClick();
    check(note(0, 0)->getToggleState() && note(0, 1)->getToggleState() && note(0, 4)->getToggleState(),
          "Note edits leaked into a second preset tab");
    first->onClick();
    check(!note(0, 0)->getToggleState() && !note(0, 1)->getToggleState() && !note(0, 4)->getToggleState()
        && note(1, 2)->getToggleState(), "Automation or an unrelated edit overwrote saved note choices");
    const auto beforeResetGestures = noteChanges.starts;
    click(allNotes);
    for (int pitchClass = 0; pitchClass < 12; ++pitchClass) check(note(0, pitchClass)->getToggleState(), "All notes left a target disabled");
    check(noteChanges.starts == beforeResetGestures + 1 && noteChanges.starts == noteChanges.ends,
          "All notes did not give the restored key a complete host gesture");

    // Numeric shortcuts still recall slots while a note key has focus.
    note(0, 0)->grabKeyboardFocus();
    const auto beforeSerial = processor.getPerformanceCommandSerial();
    check(peer->handleKeyPress(juce::KeyPress('2', juce::ModifierKeys(), '2')), "A focused note key swallowed preset shortcuts");
    peer->handleKeyUpOrDown(false);
    check(processor.getPerformanceCommandSerial() == beforeSerial + 1 && processor.getSelectedSlot() == 1,
          "A focused note key recalled the wrong preset");
    first->onClick();

    // Empty targets bypass correction, without touching manual transpose or its shared mix.
    automate("a.pitch.enabled", 1.f);
    automate("a.pitch.semitones", 5.f);
    automate("a.pitch.mix", 0.65f);
    for (int pitchClass = 0; pitchClass < 12; ++pitchClass) {
        const bool white = pitchClass != 1 && pitchClass != 3 && pitchClass != 6 && pitchClass != 8 && pitchClass != 10;
        click(note(0, pitchClass), white);
    }
    check(summary->getText().contains("No notes selected") && summary->getText().contains("bypassed"),
          "Empty note selection does not explain correction bypass");
    check(value("a.pitch.enabled") == 1.f && value("a.pitch.semitones") == 5.f && std::abs(value("a.pitch.mix") - 0.65f) < 0.00001f,
          "Empty correction selection erased manual transposition");
    saveEditorImage(processor, editor, "correction-empty");
    juce::MemoryBlock emptyState;
    processor.getStateInformation(emptyState);
    click(allNotes);
    processor.setStateInformation(emptyState.getData(), (int)emptyState.getSize());
    for (int pitchClass = 0; pitchClass < 12; ++pitchClass) check(!note(0, pitchClass)->getToggleState(), "DAW restore did not repaint a disabled note");
    click(allNotes);

    const auto beforeView = value("a.pitch.mix");
    click(transposeView);
    check(!keyboardA->isShowing() && transpose->isShowing() && mix->isShowing() && transposeView->getToggleState(),
          "Transpose view did not expose its controls and shared pitch blend");
    check(value("a.pitch.enabled") == 1.f && value("a.pitch.mix") == beforeView, "Switching pitch views changed the sound");
    click(correctionView);
    check(keyboardA->isShowing() && !transpose->isShowing() && mix->isShowing() && value("a.pitch.mix") == beforeView,
          "Correction view lost the shared pitch blend or left Transpose controls visible");
    if (processor.isStudio()) {
        click(enabled);
        amount->setValue(0.7, juce::sendNotificationSync);
        speed->setValue(0.12, juce::sendNotificationSync);
        check(value("a.correction.enabled") == 1.f && std::abs(value("a.correction.amount") - 0.7f) < 0.00001f
            && std::abs(value("a.correction.speed") - 0.12f) < 0.00001f, "Correction controls did not edit their parameters");
        speed->showTextBox();
        const auto beforeTyping = processor.getPerformanceCommandSerial();
        peer->handleKeyPress(juce::KeyPress('3', juce::ModifierKeys(), '3'));
        peer->handleKeyUpOrDown(false);
        check(processor.getPerformanceCommandSerial() == beforeTyping, "Typing retune speed recalled a preset");
        speed->hideTextBox(true);
    }

    for (const bool single : { false, true }) {
        textButton(editor, single ? "Single" : "Blend")->onClick();
        for (auto size : { juce::Point<int>(880, 680), juce::Point<int>(1000, 760) }) {
            editor.setSize(size.x, size.y);
            check(keyboardA->isShowing() && keyboardB->isShowing() == !single, "Single/Blend shows the wrong note keyboards");
            for (int side = 0; side < (single ? 1 : 2); ++side) {
                auto* keyboard = side == 0 ? keyboardA : keyboardB;
                const auto keyboardBounds = editor.getLocalArea(keyboard, keyboard->getLocalBounds());
                check(editor.getLocalBounds().contains(keyboardBounds) && keyboardBounds.getWidth() <= 520,
                      "Note keyboard overflows the editor or stops being compact");
                auto* noteStatus = find<juce::Label>(editor, side == 0 ? "A Allowed notes status" : "B Allowed notes status");
                auto* resetNotes = find<juce::TextButton>(editor, side == 0 ? "A All notes" : "B All notes");
                check(noteStatus && resetNotes && keyboard->getLocalBounds().contains(noteStatus->getBounds())
                    && keyboard->getLocalBounds().contains(resetNotes->getBounds()), "Allowed-note help or reset button is clipped");
                auto* readout = find<juce::Component>(editor, side == 0 ? "A Live pitch readout" : "B Live pitch readout");
                check(readout && readout->isShowing() == processor.isStudio(), "Pitch readout has the wrong product availability");
                if (processor.isStudio())
                    check(keyboard->getLocalBounds().contains(readout->getBounds()) && !readout->getBounds().intersects(noteStatus->getBounds()),
                          "Live pitch readout overlaps the allowed-note status or leaves the keyboard");
                for (int pitchClass = 0; pitchClass < 12; ++pitchClass) {
                    auto* key = note(side, pitchClass);
                    check(keyboard->getLocalBounds().contains(key->getBounds()) && key->getWidth() >= 21 && key->getHeight() >= 36,
                          "A piano key is clipped or too small at a supported size");
                    const bool white = pitchClass != 1 && pitchClass != 3 && pitchClass != 6 && pitchClass != 8 && pitchClass != 10;
                    const auto target = editor.getLocalPoint(key, juce::Point<int>(key->getWidth() / 2,
                        white ? key->getHeight() - 9 : key->getHeight() / 2));
                    check(editor.getComponentAt(target) == key && !key->getBounds().intersects(noteStatus->getBounds())
                        && !key->getBounds().intersects(resetNotes->getBounds())
                        && (!processor.isStudio() || !key->getBounds().intersects(readout->getBounds())),
                          "A note hitbox overlaps status, reset, readout or another control");
                }
                for (auto parameter : { amp::CorrectionEnabled, amp::CorrectionAmount, amp::CorrectionSpeed }) {
                    const auto& spec = amp::parameterSpecs()[amp::correctionIndex(side, parameter)];
                    auto* control = find<juce::Component>(editor, spec.name);
                    check(control && editor.getLocalBounds().contains(control->getBounds())
                        && !keyboardBounds.intersects(control->getBounds()), "Correction controls overlap the note keyboard");
                }
            }
            if (size.x == 880) saveEditorImage(processor, editor, single ? "correction-single-minimum" : "correction-blend-minimum");
        }
    }
    textButton(editor, "Blend")->onClick();
    for (auto pc : { 1, 3, 6, 8, 10 }) click(note(0, pc));
    saveEditorImage(processor, editor, "correction");
    auto* store = textButton(editor, "Store");
    check(store != nullptr, "Store action is missing for note choices");
    click(store);
    check(store->getButtonText() == "Cancel", "Could not arm Store for the correction sound");
    click(slotButton(editor, 3));
    first->onClick();
    click(allNotes);
    slotButton(editor, 3)->onClick();
    check(note(0, 0)->getToggleState() && !note(0, 1)->getToggleState() && !note(0, 3)->getToggleState()
        && !note(0, 6)->getToggleState() && !note(0, 8)->getToggleState() && !note(0, 10)->getToggleState(),
          "Store did not capture independent note choices in the destination tab");
    selectPage(editor, "Effects");
    check(!keyboardA->isShowing() && !keyboardB->isShowing() && !correctionView->isShowing(), "Pitch controls remained on another effects page");
    std::cout << "PASS: native white/black note clicks, host gestures, A/B and tab isolation, automation, All notes, empty selection, DAW restore, shared mix, Studio availability, number entry and minimum keyboard layouts ("
              << checkCount - firstCheck << " assertions)\n";
}

static void verifyPitchMonitoring(AmpAudioProcessor& processor, juce::AudioProcessorEditor& editor) {
    const auto firstCheck = checkCount;
    processor.recallFactoryPreset(0);
    processor.storeSlot(0);
    slotButton(editor, 1)->onClick();
    textButton(editor, "Blend")->onClick();
    selectPage(editor, "Pitch / tune");
    auto* correctionA = find<juce::TextButton>(editor, "A Correction controls");
    auto* transposeA = find<juce::TextButton>(editor, "A Transpose controls");
    correctionA->onClick();
    auto* input = find<juce::Label>(editor, "A Pitch input");
    auto* target = find<juce::Label>(editor, "A Pitch target");
    auto* inputB = find<juce::Label>(editor, "B Pitch input");
    check(input && target && inputB, "Live pitch labels are missing");
    auto set = [&](const char* id, float v) {
        auto* parameter = processor.parameters.getParameter(id);
        parameter->setValueNotifyingHost(parameter->convertTo0to1(v));
    };
    auto note = [&](int side, int pc) {
        return find<juce::ToggleButton>(editor, amp::parameterSpecs()[amp::correctionNoteIndex(side, pc)].name);
    };
    auto refreshUi = [] {
        // TimerThread advances JUCE countdowns separately from synchronous
        // dispatch. Observe a newly registered 50 ms timer, which follows the
        // already registered 20 Hz editor, rather than assuming one sleep did
        // the work. Keep the one real event loop for native keyboard dispatch.
        class DispatchBarrier final : private juce::Timer {
        public:
            DispatchBarrier() { startTimer(50); }
            ~DispatchBarrier() override { stopTimer(); }
            bool reached = false;
        private:
            void timerCallback() override { stopTimer(); reached = true; }
        } barrier;
        const auto deadline = juce::Time::getMillisecondCounterHiRes() + 1000.0;
        while (!barrier.reached && juce::Time::getMillisecondCounterHiRes() < deadline) {
            juce::Timer::callPendingTimersSynchronously();
            if (!barrier.reached) juce::Thread::sleep(2);
        }
        check(barrier.reached, "Pitch editor timer dispatch barrier timed out");
    };
    struct HostChanges final : juce::AudioProcessorListener {
        explicit HostChanges(AmpAudioProcessor& owner) : processor(owner) { processor.addListener(this); }
        ~HostChanges() override { processor.removeListener(this); }
        void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override { ++parameters; }
        void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails& details) override {
            if (details.nonParameterStateChanged) ++state;
        }
        AmpAudioProcessor& processor;
        int parameters = 0, state = 0;
    } changes(processor);
    juce::AudioBuffer<float> audio(2, 64);
    juce::MidiBuffer midi;
    double phase = 0.0;
    auto render = [&](double frequency, bool hostBypass = false) {
        const auto parameterChanges = changes.parameters, stateChanges = changes.state;
        juce::MemoryBlock before, after;
        processor.getStateInformation(before);
        refreshUi(); // Apply visibility/Clean requests before audio starts.
        for (int block = 0; block < 512; ++block) {
            for (int sample = 0; sample < audio.getNumSamples(); ++sample) {
                const float value = frequency > 0.0 ? 0.2f * (float)std::sin(phase) : 0.f;
                phase += juce::MathConstants<double>::twoPi * frequency / 48000.0;
                if (phase > juce::MathConstants<double>::twoPi) phase -= juce::MathConstants<double>::twoPi;
                for (int channel = 0; channel < audio.getNumChannels(); ++channel) audio.setSample(channel, sample, value);
            }
            if (hostBypass) processor.processBlockBypassed(audio, midi);
            else processor.processBlock(audio, midi);
        }
        refreshUi();
        processor.getStateInformation(after);
        check(changes.parameters == parameterChanges && changes.state == stateChanges && before == after,
              "Pitch telemetry edited a host parameter or the saved preset/state");
    };
    auto expectRoles = [&](int incoming, int destination) {
        // Inspect actual painted key pixels, rather than a duplicate role flag.
        // White markers sit beside the label; black markers have their own
        // top row. Both are separate from allowed bars and focus outlines.
        for (int pc = 0; pc < 12; ++pc) {
            auto* key = note(0, pc);
            check(key != nullptr, "Pitch monitor could not find a note key");
            const auto image = key->createComponentSnapshot(key->getLocalBounds());
            const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
            const int y = black ? 6 : key->getHeight() - 12;
            check((image.getPixelAt(6, y) == juce::Colour(0xff328a98)) == (pc == incoming),
                  "Input marker was missing, stale, or painted on the wrong note");
            check((image.getPixelAt(key->getWidth() - 6, y) == juce::Colour(0xffd6512c)) == (pc == destination),
                  "Target marker was missing, stale, or confused with note eligibility");
        }
    };

    set("effects.bypass", 0.f);
    set("gate.enabled", 0.f);
    set("compressor.enabled", 0.f);
    for (int side = 0; side < 2; ++side) {
        const juce::String prefix(side == 0 ? "a." : "b.");
        for (auto id : { "synth.enabled", "pitch.enabled", "pitch.semitones", "pitch.cents" }) set((prefix + id).toRawUTF8(), 0.f);
        for (auto id : { "correction.enabled", "correction.amount", "pitch.mix" }) set((prefix + id).toRawUTF8(), 1.f);
        for (int pc = 0; pc < 12; ++pc)
            set(amp::parameterSpecs()[amp::correctionNoteIndex(side, pc)].id, side == 0 ? (pc == 8 || pc == 9 ? 1.f : 0.f) : 1.f);
    }
    refreshUi();
    check(input->getText().contains("Listening"), "A newly opened monitor reused a cached reading");
    render(440.0);
    if (!processor.isStudio()) {
        check(!input->isShowing() && processor.getPitchReading(0).frequency == 0.f && processor.getPitchReading(1).frequency == 0.f,
              "Live enabled pitch analysis or exposed a Studio-only readout");
        expectRoles(-1, -1);
        selectPage(editor, "Effects");
        std::cout << "PASS: Live keeps pitch monitoring disabled (" << checkCount - firstCheck << " assertions)\n";
        return;
    }
    check(input->getText() == "Input A4" && target->getText() == "Target A4" && inputB->getText() == "Input A4",
          "Rendered 440 Hz audio did not reach the independent A/B pitch readouts");
    expectRoles(9, 9);
    saveEditorImage(processor, editor, "pitch-monitor-same-note");

    auto* a = note(0, 9);
    a->setToggleState(false, juce::dontSendNotification);
    a->onClick();
    render(440.0);
    check(!a->getToggleState() && input->getText() == "Input A4" && target->getText() == "Target G#4",
          "Excluding the played note erased its input reading or failed to move the target");
    expectRoles(9, 8);
    saveEditorImage(processor, editor, "pitch-monitor");
    editor.setSize(880, 680);
    expectRoles(9, 8);
    saveEditorImage(processor, editor, "pitch-monitor-blend-minimum");
    textButton(editor, "Single")->onClick();
    check(processor.getPitchReading(1).frequency == 0.f && inputB->getText().contains("Listening"),
          "Single mode left the hidden B monitor active");
    render(440.0);
    expectRoles(9, 8);
    saveEditorImage(processor, editor, "pitch-monitor-single-minimum");
    textButton(editor, "Blend")->onClick();
    check(inputB->getText().contains("Listening"), "Revealing B immediately reused a stale note");

    // Small sharp keys need their own two-role row, separate from the label.
    set("a.correction.note.g", 1.f);
    render(415.3046976);
    expectRoles(8, 8);
    saveEditorImage(processor, editor, "pitch-monitor-sharp-same-minimum");
    auto* gs = note(0, 8);
    gs->setToggleState(false, juce::dontSendNotification);
    gs->onClick();
    gs->grabKeyboardFocus();
    render(415.3046976);
    check(!gs->getToggleState() && input->getText() == "Input G#4" && target->getText() == "Target G4",
          "An excluded sharp key hid the input or overlapped its target reading");
    expectRoles(8, 7);
    saveEditorImage(processor, editor, "pitch-monitor-sharp-excluded-minimum");
    set("a.correction.note.g", 0.f);
    set("a.correction.note.gs", 1.f);
    editor.setSize(1000, 760);

    for (const char* id : { "a.correction.enabled", "a.correction.amount", "a.pitch.mix" }) {
        set(id, 0.f);
        render(440.0);
        check(input->getText() == "Input A4" && !target->getText().contains("G#"),
              "Inactive correction lost its useful input monitor or advertised an active target");
        expectRoles(9, -1);
        set(id, 1.f);
    }
    set("a.correction.note.gs", 0.f);
    render(440.0);
    expectRoles(9, -1);
    set("a.correction.note.gs", 1.f);
    set("effects.bypass", 1.f);
    render(440.0);
    check(input->getText() == "Clean comparison" && processor.getPitchReading(0).frequency == 0.f
        && processor.getPitchReading(1).frequency == 0.f, "Clean comparison kept pitch monitoring active");
    expectRoles(-1, -1);
    set("effects.bypass", 0.f);
    render(523.2511306);
    check(input->getText() == "Input C5", "Incoming highlight did not follow a newly played pitch");
    expectRoles(0, 8);

    render(0.0);
    check(input->getText().contains("Listening"), "Silence left a detected note in the readout");
    expectRoles(-1, -1);
    render(440.0);
    expectRoles(9, 8);
    juce::Thread::sleep(280);
    refreshUi();
    check(input->getText().contains("Listening"), "Stopped audio callbacks left a stale pitch lit");
    expectRoles(-1, -1);
    render(440.0, true);
    expectRoles(-1, -1);

    render(440.0);
    transposeA->onClick();
    check(processor.getPitchReading(0).frequency == 0.f && input->getText().contains("Listening")
        && processor.getPitchReading(1).frequency > 0.f, "Transpose view did not independently stop A monitoring");
    correctionA->onClick();
    refreshUi();
    check(input->getText().contains("Listening"), "Returning to Correction displayed a pre-activation reading");
    render(440.0);
    selectPage(editor, "Effects");
    check(processor.getPitchReading(0).frequency == 0.f && processor.getPitchReading(1).frequency == 0.f,
          "Leaving Pitch / tune kept hidden monitors active");
    selectPage(editor, "Pitch / tune");
    render(440.0);
    editor.setVisible(false);
    check(processor.getPitchReading(0).frequency == 0.f && processor.getPitchReading(1).frequency == 0.f,
          "Hiding the editor kept pitch analysis active");
    editor.setVisible(true);
    check(input->getText().contains("Listening"), "Showing the editor revived a stale pitch");
    selectPage(editor, "Effects");
    std::cout << "PASS: real-audio input/target readouts, excluded-key and same-note markers, independent visibility, silence, stopped callbacks, inactive correction, saved-state isolation and minimum layouts ("
              << checkCount - firstCheck << " assertions)\n";
}

static void verifyStageReordering(AmpAudioProcessor& processor, juce::AudioProcessorEditor& editor) {
    const auto firstCheck = checkCount;
    struct HostChanges final : juce::AudioProcessorListener {
        explicit HostChanges(AmpAudioProcessor& p) : owner(p) { owner.addListener(this); }
        ~HostChanges() override { owner.removeListener(this); }
        void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override { ++parameters; }
        void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails& details) override {
            if (details.nonParameterStateChanged) ++state;
        }
        void reset() { parameters = 0; state = 0; }
        AmpAudioProcessor& owner;
        std::atomic<int> parameters { 0 }, state { 0 };
    } changes(processor);

    auto stageButtons = [&] {
        std::vector<juce::TextButton*> result;
        for (auto* child : editor.getChildren())
            if (auto* button = dynamic_cast<juce::TextButton*>(child))
                if (button->getTitle().startsWith("Signal stage ")) result.push_back(button);
        std::sort(result.begin(), result.end(), [](auto* a, auto* b) { return a->getX() < b->getX(); });
        check(result.size() == 8, "Signal strip did not expose eight accessible stage buttons");
        return result;
    };
    auto* peer = editor.getPeer();
    check(peer != nullptr, "Stage reordering needs a real editor peer");
    auto mouseTime = juce::Time::currentTimeMillis();
    auto mouse = [&](juce::Point<float> position, bool down) {
        // JUCE's mouse hover checks read the live OS cursor, not the last
        // peer-injected position. Keep both aligned so sub-threshold button
        // drags exercise the same hit testing as a real desktop mouse.
        auto source = juce::Desktop::getInstance().getMainMouseSource();
        const auto screenPosition = editor.localPointToGlobal(position);
        source.setScreenPosition(screenPosition);
        check(source.getScreenPosition().getDistanceFrom(screenPosition) <= 1.5f,
              "The mouse fixture could not position the desktop cursor");
        const auto withinPeer = peer->getComponent().getLocalPoint(&editor, position);
        peer->handleMouseEvent(juce::MouseInputSource::mouse, withinPeer,
                              juce::ModifierKeys(down ? juce::ModifierKeys::leftButtonModifier : 0),
                              0.f, 0.f, ++mouseTime);
    };
    auto begin = [&](int index, bool handle = true) {
        auto* button = stageButtons()[(std::size_t)index];
        const auto point = juce::Point<float>((float)button->getX() + (handle ? 11.f : (float)button->getWidth() * 0.5f),
                                              (float)button->getBounds().getCentreY());
        mouse(point, false);
        mouse(point, true);
        return point;
    };
    auto edge = [&](bool end) {
        const auto buttons = stageButtons();
        return juce::Point<float>((float)(end ? buttons.back()->getRight() + 4 : buttons.front()->getX() - 4),
                                 (float)buttons.front()->getBounds().getCentreY());
    };
    auto isOrangeAt = [&](juce::Point<int> point) {
        const auto image = editor.createComponentSnapshot(editor.getLocalBounds());
        const auto pixel = image.getPixelAt(point.x, point.y);
        return pixel.getRed() > 150 && pixel.getGreen() < 150 && pixel.getBlue() < 100;
    };
    auto reset = [&] {
        processor.recallFactoryPreset(0);
        processor.storeSlot(0);
        slotButton(editor, 1)->onClick();
        selectPage(editor, "Effects");
        changes.reset();
    };

    reset();
    const auto original = processor.getStageOrder();
    check(original == amp::defaultOrder, "Warm-room fixture did not use the default route");
    auto* earlier = textButton(editor, "Earlier");
    auto* later = textButton(editor, "Later");
    check(earlier && later && earlier->onClick && later->onClick, "Earlier/Later controls were removed");
    for (auto size : { juce::Point<int>(880, 680), juce::Point<int>(1000, 760) }) {
        editor.setSize(size.x, size.y);
        for (auto* button : stageButtons())
            check(button->getWidth() >= 95 && button->getHeight() >= 35
                && editor.getLocalBounds().contains(button->getBounds()), "A drag target is clipped or too small");
    }

    // Reorder while a parameter is automated. This must save only the route,
    // preserving the saved tab's parameter values and emitting one host state change.
    const float savedDrive = processor.parameters.getRawParameterValue("a.drive")->load();
    auto* drive = processor.parameters.getParameter("a.drive");
    drive->setValueNotifyingHost(drive->convertTo0to1(0.91f));
    changes.reset();
    const auto rightEdge = edge(true);
    const auto markerPoint = juce::Point<int>((int)rightEdge.x - 1, (int)rightEdge.y);
    check(!isOrangeAt(markerPoint), "Insertion marker was visible before dragging");
    const auto from = begin(0);
    mouse(from.translated(3.f, 0.f), true);
    check(processor.getStageOrder() == original && changes.state == 0, "Small pointer movement changed the route");
    mouse(rightEdge, true);
    check(processor.getStageOrder() == original && changes.state == 0, "Drag preview committed before release");
    check(isOrangeAt(markerPoint), "A valid insertion preview was not visible");
    saveEditorImage(processor, editor, "drag-preview");
    mouse(rightEdge, false);
    auto gateLast = original;
    std::rotate(gateLast.begin(), gateLast.begin() + 1, gateLast.end());
    check(processor.getStageOrder() == gateLast, "Forward drag did not insert Gate after Reverb");
    check(changes.state == 1 && changes.parameters == 0, "Drag did not use one non-parameter host notification");
    check(processor.getEditingSlot() == 0 && stageButtons().back()->getToggleState(), "Drag lost the selected stage or editable tab");
    check(earlier->isEnabled() && !later->isEnabled(), "Move buttons did not follow the stage's new position");
    check(textButton(editor, "Effects")->getToggleState(), "A drop also clicked a different stage/page");
    check(!isOrangeAt(markerPoint), "Insertion preview remained after the drop");
    check(std::abs(processor.parameters.getRawParameterValue("a.drive")->load() - 0.91f) < .00001f,
          "Reordering changed an automated parameter");

    juce::MemoryBlock savedState;
    processor.getStateInformation(savedState);
    AmpAudioProcessor restored;
    restored.setStateInformation(savedState.getData(), (int)savedState.getSize());
    check(restored.getStageOrder() == gateLast, "DAW state did not preserve the dragged route");
    restored.recallSlot(0);
    check(restored.getStageOrder() == gateLast
        && std::abs(restored.parameters.getRawParameterValue("a.drive")->load() - savedDrive) < .00001f,
        "Dragged route did not persist in the tab independently of automation");
    juce::String error, message;
    const auto sound = processor.exportPresetFile("Dragged route", false, error);
    check(error.isEmpty() && restored.importPresetFile(sound, false, message) && restored.getStageOrder() == gateLast,
          "Sound export/import lost the dragged route");
    const auto bank = processor.exportPresetFile("Drag test bank", true, error);
    check(error.isEmpty() && restored.importPresetFile(bank, true, message), "Could not round-trip the reordered bank");
    restored.recallSlot(0);
    check(restored.getStageOrder() == gateLast, "Bank export/import lost the tab's dragged route");
    slotButton(editor, 2)->onClick();
    slotButton(editor, 1)->onClick();
    check(processor.getStageOrder() == gateLast
        && std::abs(processor.parameters.getRawParameterValue("a.drive")->load() - savedDrive) < .00001f,
        "Changing tabs discarded the route or captured host automation");

    // Reverse direction in the compact layout, starting anywhere on the chip.
    editor.setSize(880, 680);
    changes.reset();
    begin(7, false);
    const auto leftEdge = edge(false);
    mouse(leftEdge, true); mouse(leftEdge, false);
    check(processor.getStageOrder() == original && changes.state == 1, "Reverse drag failed at minimum size");
    check(!earlier->isEnabled() && later->isEnabled(), "First-position move-button bounds are incorrect");
    saveEditorImage(processor, editor, "drag-minimum");

    // A click with tiny hand motion still selects the stage and opens its page.
    changes.reset();
    const auto synth = begin(2, false);
    mouse(synth.translated(2.f, 1.f), true); mouse(synth.translated(2.f, 1.f), false);
    check(processor.getStageOrder() == original && changes.state == 0, "A stage click reordered the chain");
    check(textButton(editor, "Synth voice")->getToggleState() && stageButtons()[2]->getToggleState(),
          "Simple click selection/page navigation was not retained");

    // Release inside the original insertion region: a true no-op, with no dirty signal.
    const auto own = begin(2);
    mouse(own.translated(20.f, 0.f), true); mouse(own.translated(20.f, 0.f), false);
    check(processor.getStageOrder() == original && changes.state == 0, "Same-position drop was not a no-op");
    begin(2);
    const auto outside = edge(true).translated(0.f, -65.f);
    mouse(outside, true); mouse(outside, false);
    check(processor.getStageOrder() == original && changes.state == 0, "Dropping outside the strip changed the route");

    begin(0); mouse(edge(true), true);
    check(peer->handleKeyPress(juce::KeyPress(juce::KeyPress::escapeKey)), "Escape was not consumed during a drag");
    mouse(edge(true), false);
    check(processor.getStageOrder() == original && changes.state == 0, "Escape did not cancel the reorder");

    begin(0); mouse(edge(true), true);
    editor.setSize(1000, 760);
    mouse(edge(true), false);
    check(processor.getStageOrder() == original && changes.state == 0, "Resizing committed an obsolete drag target");

    auto* hostControl = textButton(*editor.getParentComponent(), "Host control");
    check(hostControl != nullptr, "Host focus fixture is missing");
    begin(0); mouse(edge(true), true);
    hostControl->grabKeyboardFocus();
    mouse(edge(true), false);
    check(processor.getStageOrder() == original && changes.state == 0, "Losing editor focus did not cancel the drag");

    begin(0); mouse(edge(true), true);
    processor.storeSlot(1); // Make the other preset's route identical deliberately.
    check(processor.applyPerformanceControl(2), "Could not simulate a same-order camera preset recall");
    const auto afterRecall = changes.state.load();
    mouse(edge(true), false);
    check(processor.getStageOrder() == original && changes.state == afterRecall && processor.getEditingSlot() == 1,
          "A pending drag modified a different preset with the same route");

    reset();
    begin(0); // Recall before the pointer crosses the threshold, with identical name/order/tab.
    check(processor.applyPerformanceControl(1), "Could not simulate a same-preset recall before dragging");
    const auto beforeThresholdRecall = changes.state.load();
    mouse(edge(true), true); mouse(edge(true), false);
    check(processor.getStageOrder() == original && changes.state == beforeThresholdRecall,
          "A recall before the drag threshold replaced the original pointer-down context");

    // Restoring an identical DAW state does not change the name, tab, route, or
    // performance-command serial. Its publication revision must still cancel.
    for (const bool crossThreshold : { false, true }) {
        reset();
        juce::MemoryBlock unchangedState;
        processor.getStateInformation(unchangedState);
        const auto revisionBeforeRestore = processor.getSnapshotRevision();
        begin(0);
        if (crossThreshold) mouse(edge(true), true);
        processor.setStateInformation(unchangedState.getData(), (int)unchangedState.getSize());
        const auto afterRestore = changes.state.load();
        check(processor.getSnapshotRevision() != revisionBeforeRestore
            && (processor.getSnapshotRevision() & 1u) == 0u, "State restore did not publish a completed snapshot revision");
        mouse(edge(true), true); mouse(edge(true), false);
        check(processor.getStageOrder() == original && changes.state == afterRestore,
              "An identical host state restore did not invalidate the pending stage drag");
    }

    // The processor repeats the guard under its writer lock, covering a host
    // restore that begins after the editor's final check but before the drop.
    reset();
    const auto staleRevision = processor.getSnapshotRevision();
    processor.recallSlot(0);
    changes.reset();
    check(!processor.tryMoveStage(0, 7, staleRevision, original)
        && processor.getStageOrder() == original && changes.state == 0 && changes.parameters == 0,
        "A stale snapshot revision committed a drop or notified the host");
    auto obsoleteOrder = original;
    std::swap(obsoleteOrder[0], obsoleteOrder[1]);
    check(!processor.tryMoveStage(0, 7, processor.getSnapshotRevision(), obsoleteOrder)
        && processor.getStageOrder() == original && changes.state == 0 && changes.parameters == 0,
        "An obsolete route committed a drop or notified the host");
    check(!processor.tryMoveStage(2, 2, processor.getSnapshotRevision(), original)
        && processor.getStageOrder() == original && changes.state == 0 && changes.parameters == 0,
        "A guarded no-op drop notified the host");

    reset();
    begin(0); mouse(edge(true), true);
    processor.moveStage(2, 3);
    const auto externallyChanged = processor.getStageOrder();
    const auto afterExternalMove = changes.state.load();
    mouse(edge(true), false);
    check(processor.getStageOrder() == externallyChanged && changes.state == afterExternalMove,
          "A pending drag overwrote an intervening route change");

    reset();
    begin(0); mouse(edge(true), true);
    check(processor.renameCurrentPreset("Replacement sound", message), "Could not set up named-sound replacement");
    const auto afterRename = changes.state.load();
    mouse(edge(true), false);
    check(processor.getStageOrder() == original && changes.state == afterRename,
          "A pending drag survived replacement of its named sound");

    // The retained buttons remain useful from the keyboard. Enter dispatches
    // JUCE's normal asynchronous click, so exercise its message loop once here.
    reset();
    stageButtons()[2]->onClick();
    auto earlierAction = earlier->onClick;
    auto laterAction = later->onClick;
    bool earlierWorked = false, laterAccepted = false, laterDispatched = false;
    earlier->onClick = [&] {
        earlierAction();
        auto expected = original;
        std::swap(expected[1], expected[2]);
        earlierWorked = processor.getStageOrder() == expected;
        later->grabKeyboardFocus();
        laterAccepted = later->hasKeyboardFocus(false)
            && peer->handleKeyPress(juce::KeyPress(juce::KeyPress::returnKey));
    };
    later->onClick = [&] {
        laterAction();
        laterDispatched = true;
        juce::MessageManager::getInstance()->stopDispatchLoop();
    };
    struct DispatchTimeout final : juce::Timer {
        void timerCallback() override { stopTimer(); juce::MessageManager::getInstance()->stopDispatchLoop(); }
    } timeout;
    // Exercise note toggles through the same native key dispatch before the
    // retained move buttons, sharing one real JUCE event loop.
    selectPage(editor, "Pitch / tune");
    auto* natural = find<juce::ToggleButton>(editor, "A Allow C");
    auto* sharp = find<juce::ToggleButton>(editor, "A Allow C#");
    check(natural && sharp && natural->isShowing() && sharp->isShowing(), "Keyboard activation fixture cannot see the piano keys");
    auto naturalAction = natural->onClick;
    auto sharpAction = sharp->onClick;
    bool naturalWorked = false, sharpAccepted = false, sharpWorked = false, earlierAccepted = false;
    const auto beforeNoteKeys = processor.getPerformanceCommandSerial();
    natural->onClick = [&] {
        naturalAction();
        naturalWorked = !natural->getToggleState() && processor.parameters.getRawParameterValue("a.correction.note.c")->load() == 0.f;
        sharp->grabKeyboardFocus();
        sharpAccepted = sharp->hasKeyboardFocus(false) && peer->handleKeyPress(juce::KeyPress(juce::KeyPress::returnKey));
    };
    sharp->onClick = [&] {
        sharpAction();
        sharpWorked = !sharp->getToggleState() && processor.parameters.getRawParameterValue("a.correction.note.cs")->load() == 0.f;
        selectPage(editor, "Effects");
        changes.reset(); // Remaining assertions concern the Earlier/Later actions.
        earlier->grabKeyboardFocus();
        earlierAccepted = earlier->hasKeyboardFocus(false) && peer->handleKeyPress(juce::KeyPress(juce::KeyPress::returnKey));
    };
    natural->grabKeyboardFocus();
    check(natural->hasKeyboardFocus(false) && peer->handleKeyPress(juce::KeyPress(juce::KeyPress::spaceKey)),
          "An allowed-note toggle is not Space-key accessible");
    timeout.startTimer(3000);
    juce::MessageManager::getInstance()->runDispatchLoop();
    timeout.stopTimer();
    natural->onClick = std::move(naturalAction);
    sharp->onClick = std::move(sharpAction);
    earlier->onClick = std::move(earlierAction);
    later->onClick = std::move(laterAction);
    check(naturalWorked && sharpAccepted && sharpWorked && processor.getPerformanceCommandSerial() == beforeNoteKeys,
          "Space/Return did not toggle white/black pitch targets or also recalled a preset");
    check(earlierAccepted && earlierWorked && laterAccepted && laterDispatched && processor.getStageOrder() == original && changes.state == 2,
          "Keyboard Earlier/Later did not use the existing reorder path");
    check(changes.parameters == 0, "Retained move buttons wrote unrelated parameters");
    std::cout << "PASS: drag handles, both directions/sizes, insertion preview, threshold/clicks, no-op and cancelled drops, preset-change cancellation, host notifications, saved routes and retained keyboard buttons ("
              << checkCount - firstCheck << " assertions)\n";
}

int main() {
    try {
        juce::ScopedJuceInitialiser_GUI gui;
        AmpAudioProcessor processor;
        processor.prepareToPlay(48000.0, 64);
        juce::Component hostWindow;
        hostWindow.setBounds(0, 0, 1100, 900);
        hostWindow.addToDesktop(0);
        hostWindow.setVisible(true);
        juce::TextButton hostControl("Host control");
        hostWindow.addAndMakeVisible(hostControl);
        hostControl.setBounds(20, 5, 120, 30);
        hostControl.grabKeyboardFocus();
        std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
        hostWindow.addAndMakeVisible(*editor);
        editor->setTopLeftPosition(0, 40);
        editor->setVisible(true);
        check(hostControl.hasKeyboardFocus(false), "Editor construction/showing grabbed keyboard focus");
        verifyKeys(processor, *editor, hostControl);
        verifyPresets(processor, *editor);
        verifyPresetTabs(processor, *editor);
        verifyPitchCorrection(processor, *editor);
        verifyPitchMonitoring(processor, *editor);
        verifyStageReordering(processor, *editor);
        processor.releaseResources();
        std::cout << "PASS: editor construction/showing preserves host focus (" << checkCount << " total assertions)\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
