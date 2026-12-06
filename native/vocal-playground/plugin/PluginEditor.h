#pragma once
#include "PianoRoll.h"
#include <juce_gui_extra/juce_gui_extra.h>

class VocalNoteButton final : public juce::TextButton {
public:
    bool input = false, target = false, black = false;
    void paintButton(juce::Graphics&, bool hovered, bool down) override;
};

class VocalEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit VocalEditor(VocalProcessor&);
    ~VocalEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;
    void addSlider(juce::Slider&, vocal::Parameter, const juce::String&);
    void addCombo(juce::ComboBox&, vocal::Parameter, const juce::StringArray&);
    VocalProcessor& processor;
    juce::LookAndFeel_V4 look;
    PianoRoll piano{processor};
    juce::TextButton page{"Piano roll"};
    juce::ComboBox source, anchor;
    juce::Slider clarity, window, rollMix;
    juce::ComboBox preset, key, scale, character;
    juce::Slider amount, speed, mix, brightness, octave, hold, release, output;
    juce::ToggleButton tune {"Pitch correction"}, compare {"Hear original"};
    std::array<VocalNoteButton, 12> notes;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliderAttachments;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> comboAttachments;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonAttachments;
    juce::String description, pitchText;
    std::uint64_t serial = 0;
    int staleFrames = 0;
    float peak = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VocalEditor)
};
