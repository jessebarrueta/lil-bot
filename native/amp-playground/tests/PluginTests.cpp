#include "PluginProcessor.h"
#include <cmath>
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>

namespace {
void check(bool condition, const char* description) { if (!condition) throw std::runtime_error(description); }
void set(AmpAudioProcessor& processor, std::size_t index, float value) {
    auto* p = processor.parameters.getParameter(amp::parameterSpecs()[index].id);
    p->setValueNotifyingHost(p->convertTo0to1(value));
}
float get(AmpAudioProcessor& processor, std::size_t index) { return processor.parameters.getRawParameterValue(amp::parameterSpecs()[index].id)->load(); }

void parameterContract() {
    AmpAudioProcessor processor;
    check(processor.getParameters().size() == 64, "Expected all 64 automatable parameters");
    std::set<juce::String> ids;
    for (const auto& spec : amp::parameterSpecs()) {
        auto* parameter = processor.parameters.getParameter(spec.id);
        check(parameter != nullptr && parameter->isAutomatable(), "Missing automatable native parameter");
        check(ids.insert(parameter->paramID).second, "Duplicate immutable parameter ID");
        check(parameter->getVersionHint() == 1, "AU version hints must be stable and nonzero");
    }
    auto layout = processor.getBusesLayout();
    layout.inputBuses.getReference(0) = juce::AudioChannelSet::mono();
    layout.outputBuses.getReference(0) = juce::AudioChannelSet::mono();
    check(processor.isBusesLayoutSupported(layout), "Mono insert unavailable");
    layout.outputBuses.getReference(0) = juce::AudioChannelSet::stereo();
    check(processor.isBusesLayoutSupported(layout), "Mono-to-stereo insert unavailable");
    layout.inputBuses.getReference(0) = juce::AudioChannelSet::stereo();
    check(processor.isBusesLayoutSupported(layout), "Stereo insert unavailable");
    layout.outputBuses.getReference(0) = juce::AudioChannelSet::create5point1();
    check(!processor.isBusesLayoutSupported(layout), "Unsupported channel layout accepted");
}

void stateAndSlots() {
    AmpAudioProcessor first;
    struct ReentrantHost final : juce::AudioProcessorListener {
        bool captured = false;
        juce::MemoryBlock state;
        void audioProcessorParameterChanged(juce::AudioProcessor* p, int, float) override {
            if (!captured) { captured = true; p->getStateInformation(state); }
        }
        void audioProcessorChanged(juce::AudioProcessor*, const juce::AudioProcessorListener::ChangeDetails&) override {}
    } host;
    first.addListener(&host);
    first.recallFactoryPreset(13);
    check(!first.getPresetName().endsWith(" *"), "Fresh factory sound is incorrectly marked modified");
    first.removeListener(&host);
    check(host.captured && host.state.getSize() > 0, "Synchronous host state request did not complete during recall");
    AmpAudioProcessor midRecall;
    midRecall.setStateInformation(host.state.getData(), static_cast<int>(host.state.getSize()));
    for (std::size_t i = 0; i < amp::parameterCount; ++i)
        check(std::abs(get(first, i) - get(midRecall, i)) < 1e-4f, "Host state request captured a partial recall");
    set(first, amp::Morph, .713f);
    set(first, amp::sideIndex(0, amp::SynthDetune), -13.25f);
    set(first, amp::OutputGain, .42f);
    first.moveStage(0, 7);
    const auto order = first.getStageOrder();
    first.storeSlot(3);
    check(first.getSelectedSlot() == 3, "Stored slot is not selected");
    set(first, amp::Morph, .714f);
    check(first.getSelectedSlot() == -1 && first.getPresetName().endsWith(" *"), "Edited sound still appears saved");
    set(first, amp::Morph, .713f);
    juce::MemoryBlock saved;
    first.getStateInformation(saved);
    check(saved.getSize() > 1000 && saved.getSize() < 1024 * 1024, "Invalid serialized state size");
    AmpAudioProcessor restored;
    restored.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    for (std::size_t i = 0; i < amp::parameterCount; ++i) check(std::abs(get(first, i) - get(restored, i)) < 1e-4f, "Parameter lost on session restore");
    check(restored.getStageOrder() == order, "Creative stage order lost on restore");
    check(restored.getSlotName(3) == first.getSlotName(3), "Slot name lost on restore");
    restored.recallFactoryPreset(0);
    restored.recallSlot(3);
    check(std::abs(get(restored, amp::Morph) - .713f) < 1e-4f, "Slot stores a label instead of full tone values");
    check(std::abs(get(restored, amp::sideIndex(0, amp::SynthDetune)) + 13.25f) < 1e-4f, "Slot oscillator settings not retained");
    check(restored.getStageOrder() == order, "Slot routing snapshot not retained");
    const float before = get(restored, amp::Morph);
    const char garbage[] = "not a native state";
    restored.setStateInformation(garbage, sizeof(garbage));
    check(get(restored, amp::Morph) == before, "Malformed state changed sound");
    restored.moveStage(-1, 99);
    check(restored.getStageOrder() == order, "Invalid routing change accepted");
}

void audioContract() {
    for (const double rate : { 44100.0, 48000.0, 96000.0 }) {
        AmpAudioProcessor processor;
        processor.setRateAndBufferSizeDetails(rate, 64);
        processor.prepareToPlay(rate, 64);
        const int latency = processor.getLatencySamples();
        check(processor.isStudio() ? latency > 0 : latency == 0, "Incorrect fixed host latency mode");
        juce::MidiBuffer midi;
        int frame = 0;
        for (int block = 0; block < 160; ++block) {
            const int size = std::array<int, 8>{{ 0, 1, 32, 64, 127, 128, 513, 1024 }}[static_cast<std::size_t>(block % 8)];
            juce::AudioBuffer<float> audio(2, size);
            for (int i = 0; i < size; ++i) {
                audio.setSample(0, i, static_cast<float>(.2 * std::sin(6.283185307179586 * 110.0 * (frame + i) / rate)));
                audio.setSample(1, i, 0.f);
            }
            if (size > 2 && block == 10) audio.setSample(0, 2, std::numeric_limits<float>::quiet_NaN());
            if (block == 20) processor.recallFactoryPreset(13);
            if (block == 40) processor.moveStage(0, 7);
            if (block == 60) set(processor, amp::Morph, 1.f);
            if (block == 80) set(processor, amp::sideIndex(0, amp::PitchEnabled), 1.f);
            processor.processBlock(audio, midi);
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < size; ++i)
                check(std::isfinite(audio.getSample(ch, i)) && std::abs(audio.getSample(ch, i)) <= 1.001f, "Nonfinite/unbounded wrapper output");
            check(processor.getLatencySamples() == latency, "Automation or routing changed reported latency");
            frame += size;
        }

        // A DAW bypass is unity dry (unlike clean comparison), aligned to fixed latency.
        frame = 0;
        for (int block = 0; block < 250; ++block) {
            juce::AudioBuffer<float> audio(2, 64);
            for (int i = 0; i < 64; ++i) for (int ch = 0; ch < 2; ++ch)
                audio.setSample(ch, i, static_cast<float>((ch ? -.15 : .2) * std::sin(6.283185307179586 * 211.0 * (frame + i) / rate)));
            processor.processBlockBypassed(audio, midi);
            if (frame > latency + static_cast<int>(rate * .03))
                for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 64; ++i) {
                    const float expected = static_cast<float>((ch ? -.15 : .2) * std::sin(6.283185307179586 * 211.0 * (frame + i - latency) / rate));
                    check(std::abs(audio.getSample(ch, i) - expected) < 2e-6f, "Host bypass is not unity and latency-aligned");
                }
            frame += 64;
        }
        processor.releaseResources();
    }
}
}

int main() {
    juce::ScopedJuceInitialiser_GUI initialize;
    try {
        parameterContract(); std::cout << "PASS: stable parameters and supported bus layouts\n";
        stateAndSlots(); std::cout << "PASS: complete session, routing and slot state; malformed-state handling\n";
        audioContract(); std::cout << "PASS: changing host blocks, rates, automation, fixed latency and aligned unity bypass\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n'; return 1;
    }
}
