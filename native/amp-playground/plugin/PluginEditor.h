#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>

class AmpAudioProcessor;

class AmpAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                      private juce::Timer {
public:
    explicit AmpAudioProcessorEditor(AmpAudioProcessor&);
    ~AmpAudioProcessorEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    void timerCallback() override;
    void focusLost(FocusChangeType) override;
    void focusOfChildComponentChanged(FocusChangeType) override;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AmpAudioProcessorEditor)
};
