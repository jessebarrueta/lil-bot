// Optional real JUCE editor event checks. See tests/editor/README.md.
#include "PluginProcessor.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_graphics/juce_graphics.h>
#include <iostream>
#include <memory>
#include <cmath>
#include <stdexcept>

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
    check(report.contains("Amp Playground diagnostic report") && report.contains("0.1.0-alpha.5")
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
    auto stream = directory.getChildFile(name).createOutputStream();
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
        processor.releaseResources();
        std::cout << "PASS: editor construction/showing preserves host focus (" << checkCount << " total assertions)\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
