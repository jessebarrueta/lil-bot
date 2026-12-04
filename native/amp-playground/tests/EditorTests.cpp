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
        processor.releaseResources();
        std::cout << "PASS: editor construction/showing preserves host focus (" << checkCount << " total assertions)\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
