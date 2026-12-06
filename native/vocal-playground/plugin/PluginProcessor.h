#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "VocalParameters.h"
#include "Score.h"
#include <atomic>
#include <mutex>

class VocalProcessor final : public juce::AudioProcessor {
public:
    VocalProcessor();
    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;
    void prepareToPlay(double, int) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Vocal Playground Studio"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { const auto v = values(); return .1 + v[vocal::SynthHold] * .001 + v[vocal::SynthRelease] * .016; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    juce::AudioProcessorValueTreeState parameters;
    vocal::Roll roll;
    std::atomic<double> beat{0}, tempo{120};
    std::atomic<bool> playing{false}, tracing{false};
    vocal::Values values() const noexcept;
    void loadFactory(int);
    void toggleNote(int);
    amp::PitchReading reading() const noexcept;
    std::uint64_t readingSerial() const noexcept { return telemetrySerial.load(std::memory_order_acquire); }
    float outputPeak() const noexcept { return peak.load(std::memory_order_relaxed); }
private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    void publish(const vocal::Values&, std::size_t begin, std::size_t end, bool gestures = true, bool toneOnly = false);
    void process(juce::AudioBuffer<float>&, bool);
    std::array<std::atomic<float>*, vocal::Count> raw {};
    std::atomic<std::uint64_t> revision {0}, telemetry {0}, telemetrySerial {0};
    std::atomic<float> peak {0};
    std::mutex writers; // State/preset writers only. Never used in process().
    std::mutex stateReaders; // Short snapshot copy only, never held during host callbacks.
    vocal::Values recallValues = vocal::defaults();
    vocal::Values applied = vocal::defaults();
    amp::VocalEngine engine;
    double sampleRateHz = 48000;
    bool prepared = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VocalProcessor)
};
