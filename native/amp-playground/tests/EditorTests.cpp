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
    check(report.contains("Amp Playground diagnostic report") && report.contains("0.1.0-alpha.6")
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
    earlier->grabKeyboardFocus();
    check(earlier->hasKeyboardFocus(false) && peer->handleKeyPress(juce::KeyPress(juce::KeyPress::returnKey)),
          "Earlier is not keyboard accessible");
    timeout.startTimer(3000);
    juce::MessageManager::getInstance()->runDispatchLoop();
    timeout.stopTimer();
    earlier->onClick = std::move(earlierAction);
    later->onClick = std::move(laterAction);
    check(earlierWorked && laterAccepted && laterDispatched && processor.getStageOrder() == original && changes.state == 2,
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
        verifyStageReordering(processor, *editor);
        processor.releaseResources();
        std::cout << "PASS: editor construction/showing preserves host focus (" << checkCount << " total assertions)\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
