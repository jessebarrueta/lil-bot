#include "PianoRoll.h"
#include <juce_gui_extra/juce_gui_extra.h>
#include <iostream>
#include <cmath>
#include <stdexcept>

void check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
template<class T> T* find(juce::Component& c, const juce::String& title) {
    if (auto* item = dynamic_cast<T*>(&c); item && c.getTitle() == title) return item;
    for (auto* child : c.getChildren()) if (auto* item = find<T>(*child, title)) return item;
    return nullptr;
}
int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI initialize;
    try {
        VocalProcessor p; p.prepareToPlay(48000, 256);
        std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
        editor->addToDesktop(0); editor->setVisible(true);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
        auto* preset = find<juce::ComboBox>(*editor, "Vocal preset");
        check(preset != nullptr, "Preset picker missing");
        preset->setSelectedId(4, juce::sendNotificationSync);
        check(vocal::matchingPreset(p.values()) == 3, "Preset picker did not load sound");
        auto* amount = find<juce::Slider>(*editor, "Tune intensity");
        check(amount != nullptr, "Tune control missing");
        amount->setValue(47, juce::sendNotificationSync);
        check(p.values()[vocal::Amount] == 47, "Knob did not update host parameter");
        auto* hold = find<juce::Slider>(*editor, "Note hold");
        auto* release = find<juce::Slider>(*editor, "Synth release");
        check(hold && release, "Synth envelope controls missing");
        hold->setValue(400, juce::sendNotificationSync); release->setValue(600, juce::sendNotificationSync);
        check(p.values()[vocal::SynthHold] == 400 && p.values()[vocal::SynthRelease] == 600, "Envelope controls did not update host");
        auto* note = find<juce::TextButton>(*editor, "Allow C#");
        check(note != nullptr, "Keyboard missing"); note->onClick();
        check(p.values()[vocal::Scale] == 5 && (vocal::noteMask(p.values()) & 2) == 0, "Keyboard action failed");
        auto* compare = find<juce::ToggleButton>(*editor, "Hear original voice");
        check(compare != nullptr, "Original comparison missing");
        compare->setToggleState(true, juce::sendNotificationSync);
        check(p.values()[vocal::Compare] == 1, "Original comparison failed");
        compare->setToggleState(false, juce::sendNotificationSync);
        p.loadFactory(2);
        auto* root = p.parameters.getParameter("tune.root");
        root->setValueNotifyingHost(root->convertTo0to1(9));
        auto* scale = p.parameters.getParameter("tune.scale");
        scale->setValueNotifyingHost(scale->convertTo0to1(2));
        juce::AudioBuffer<float> voice(2, 48000); juce::MidiBuffer midi;
        for (int i = 0; i < voice.getNumSamples(); ++i)
            for (int ch = 0; ch < 2; ++ch) voice.setSample(ch, i, .2f * std::sin(6.28318530718f * 226.5f * static_cast<float>(i) / 48000.f));
        p.processBlock(voice, midi);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
        for (auto* child : editor->getChildren()) if (child->isVisible()) check(editor->getLocalBounds().contains(child->getBounds()), "Control outside editor");
        const auto screenshot = editor->createComponentSnapshot(editor->getLocalBounds());
        const juce::File destination(argc > 1 ? juce::String(argv[1]) : juce::File::getCurrentWorkingDirectory().getChildFile("Vocal_Playground_Studio.png").getFullPathName());
        juce::FileOutputStream stream(destination);
        check(stream.openedOk() && stream.setPosition(0) && stream.truncate().wasOk()
            && juce::PNGImageFormat().writeImageToStream(screenshot, stream), "Could not render editor PNG");
        auto* layer=find<juce::ComboBox>(*editor,"Layer");
        check(layer!=nullptr,"Layer picker missing");
        layer->setSelectedId(3,juce::sendNotificationSync);
        check(p.values()[vocal::Source]==2,"Roll mode failed");
        auto* grid=find<PianoRoll>(*editor,"");
        check(grid && grid->isVisible(),"Roll missing");
        for(auto* c:grid->getChildren()) if(auto* b=dynamic_cast<juce::TextButton*>(c))
            if(b->getButtonText()=="Add chord") b->onClick();
        check(p.roll.snapshot().size()==3,"Chord button failed");
        juce::FileOutputStream rollImage(destination.getSiblingFile("Vocal_Roll.png"));
        rollImage.setPosition(0);rollImage.truncate();
        juce::PNGImageFormat().writeImageToStream(editor->createComponentSnapshot(editor->getLocalBounds()),rollImage);
        editor->setVisible(false); editor->removeFromDesktop(); editor.reset();
        std::cout << "PASS real editor controls, presets, keyboard, comparison and render\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << "FAIL " << e.what() << '\n'; return 1; }
}
