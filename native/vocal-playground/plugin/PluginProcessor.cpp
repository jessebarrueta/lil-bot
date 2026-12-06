#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdlib>

namespace {
static_assert(std::atomic<std::uint64_t>::is_always_lock_free, "Audio telemetry must be lock-free");
juce::StringArray choices(std::size_t index) {
    if (index == vocal::Character) return {"Soft", "Reed", "Glass", "Deep"};
    if (index == vocal::Root) return {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    if (index == vocal::Scale) return {"Chromatic", "Major", "Minor", "Major pentatonic", "Minor pentatonic", "Custom"};
    return {};
}
std::uint64_t pack(amp::PitchReading r) noexcept {
    if (!std::isfinite(r.frequency) || r.frequency <= 0 || r.confidence <= 0) return 0;
    std::uint32_t bits = 0;
    std::memcpy(&bits, &r.frequency, sizeof(bits));
    const int target = r.targetNote >= 0 && r.targetNote <= 127 ? r.targetNote + 1 : 0;
    return bits | (static_cast<std::uint64_t>(target) << 32)
        | (static_cast<std::uint64_t>(std::clamp(std::lround(r.confidence * 255), 1l, 255l)) << 40);
}
}
juce::AudioProcessorValueTreeState::ParameterLayout VocalProcessor::layout() {
    juce::AudioProcessorValueTreeState::ParameterLayout result;
    const auto& specs = vocal::specs();
    for (std::size_t i = 0; i < vocal::Count; ++i) {
        const auto& s = specs[i];
        const juce::ParameterID id {s.id, 1};
        switch (s.kind) {
            case amp::ParameterKind::Boolean:
                result.add(std::make_unique<juce::AudioParameterBool>(id, s.name, s.initial > .5f)); break;
            case amp::ParameterKind::Choice:
                result.add(std::make_unique<juce::AudioParameterChoice>(id, s.name, choices(i), static_cast<int>(s.initial))); break;
            case amp::ParameterKind::Integer:
                result.add(std::make_unique<juce::AudioParameterInt>(id, s.name, static_cast<int>(s.min), static_cast<int>(s.max), static_cast<int>(s.initial))); break;
            case amp::ParameterKind::Continuous: {
                juce::NormalisableRange<float> range(s.min, s.max);
                if (s.logarithmic) range.setSkewForCentre(std::sqrt(s.min * s.max));
                result.add(std::make_unique<juce::AudioParameterFloat>(id, s.name, range, s.initial,
                    juce::AudioParameterFloatAttributes().withLabel(s.unit)));
            }
        }
    }
    return result;
}
VocalProcessor::VocalProcessor()
    : AudioProcessor(BusesProperties().withInput("Voice", juce::AudioChannelSet::stereo(), true)
                                     .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "VocalPlaygroundState", layout()) {
    for (std::size_t i = 0; i < vocal::Count; ++i) raw[i] = parameters.getRawParameterValue(vocal::specs()[i].id);
}
bool VocalProcessor::isBusesLayoutSupported(const BusesLayout& bus) const {
    const auto in = bus.getMainInputChannelSet(), out = bus.getMainOutputChannelSet();
    return (in == juce::AudioChannelSet::mono() && (out == in || out == juce::AudioChannelSet::stereo()))
        || (in == juce::AudioChannelSet::stereo() && out == in);
}
vocal::Values VocalProcessor::values() const noexcept {
    vocal::Values v {};
    for (std::size_t i = 0; i < vocal::Count; ++i) v[i] = vocal::sanitize(i, raw[i]->load(std::memory_order_relaxed));
    return v;
}
void VocalProcessor::prepareToPlay(double rate, int) {
    engine.prepare(rate);
    applied = values();
    engine.setParameters(vocal::engineValues(applied), applied[vocal::SynthMix] * .01f, applied[vocal::OutputDb], vocal::tuningHardness(applied), applied[vocal::SynthHold] * .001f);
    engine.reset();
    setLatencySamples(engine.latencySamples());
    prepared = true; telemetry.store(0); peak.store(0);
}
void VocalProcessor::releaseResources() { prepared = false; reset(); }
void VocalProcessor::reset() { engine.reset(); telemetry.store(0); telemetrySerial.fetch_add(1); peak.store(0); }
void VocalProcessor::processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) { process(audio, false); }
void VocalProcessor::processBlockBypassed(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) { process(audio, true); }
void VocalProcessor::process(juce::AudioBuffer<float>& audio, bool bypass) {
    juce::ScopedNoDenormals noDenormals;
    const int channels = std::min(2, std::min(audio.getNumChannels(), getTotalNumOutputChannels()));
    if (!prepared || channels == 0 || getTotalNumInputChannels() == 0 || audio.getNumSamples() == 0) {
        audio.clear(); telemetry.store(0); telemetrySerial.fetch_add(1); return;
    }
    for (int ch = channels; ch < audio.getNumChannels(); ++ch) audio.clear(ch, 0, audio.getNumSamples());
    if (getTotalNumInputChannels() == 1 && channels == 2) audio.copyFrom(1, 0, audio, 0, 0, audio.getNumSamples());
    const auto before = revision.load(std::memory_order_acquire);
    if ((before & 1u) == 0) {
        const auto next = values();
        std::atomic_thread_fence(std::memory_order_acquire);
        if (revision.load(std::memory_order_acquire) == before) applied = next;
    }
    engine.setParameters(vocal::engineValues(applied), applied[vocal::SynthMix] * .01f, applied[vocal::OutputDb], vocal::tuningHardness(applied), applied[vocal::SynthHold] * .001f);
    const bool compare = bypass || applied[vocal::Compare] > .5f;
    engine.process(audio.getArrayOfWritePointers(), channels, audio.getNumSamples(), compare);
    float maximum = 0;
    for (int ch = 0; ch < channels; ++ch) maximum = std::max(maximum, audio.getMagnitude(ch, 0, audio.getNumSamples()));
    peak.store(maximum, std::memory_order_relaxed);
    telemetry.store(compare ? 0 : pack(engine.pitchReading()), std::memory_order_release);
    telemetrySerial.fetch_add(1, std::memory_order_release);
}
amp::PitchReading VocalProcessor::reading() const noexcept {
    const auto packed = telemetry.load(std::memory_order_acquire);
    amp::PitchReading r;
    if (packed == 0) return r;
    const auto bits = static_cast<std::uint32_t>(packed);
    std::memcpy(&r.frequency, &bits, sizeof(bits));
    r.targetNote = static_cast<int>((packed >> 32) & 0xffu) - 1;
    r.confidence = static_cast<float>((packed >> 40) & 0xffu) / 255.f;
    return r;
}
void VocalProcessor::publish(const vocal::Values& v, std::size_t begin, std::size_t end, bool gestures, bool toneOnly) {
    std::lock_guard<std::mutex> lock(writers);
    const auto included = [toneOnly](std::size_t i) { return !toneOnly || std::find(vocal::soundParameters.begin(), vocal::soundParameters.end(), i) != vocal::soundParameters.end(); };
    {
        std::lock_guard<std::mutex> stateLock(stateReaders);
        recallValues = values();
        for (std::size_t i = begin; i < end; ++i) if (included(i)) recallValues[i] = vocal::sanitize(i, v[i]);
        revision.fetch_add(1, std::memory_order_acq_rel);
    }
    for (std::size_t i = begin; i < end; ++i) {
        if (!included(i)) continue;
        auto* parameter = parameters.getParameter(vocal::specs()[i].id);
        if (gestures) parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->convertTo0to1(vocal::sanitize(i, v[i])));
        if (gestures) parameter->endChangeGesture();
    }
    revision.fetch_add(1, std::memory_order_release);
}
void VocalProcessor::loadFactory(int index) {
    if (index < 0 || index >= static_cast<int>(vocal::presets().size())) return;
    auto v = values();
    for (std::size_t i = 0; i < vocal::soundParameters.size(); ++i) v[vocal::soundParameters[i]] = vocal::presets()[static_cast<std::size_t>(index)].sound[i];
    publish(v, 0, vocal::Count, true, true);
}
void VocalProcessor::toggleNote(int note) {
    if (note < 0 || note >= 12) return;
    auto v = values();
    const auto mask = vocal::noteMask(v) ^ (1u << note);
    for (int n = 0; n < 12; ++n) v[vocal::NoteC + static_cast<std::size_t>(n)] = (mask & (1u << n)) != 0 ? 1.f : 0.f;
    v[vocal::Scale] = 5;
    // All note updates and the transition to Custom are one audio publication.
    publish(v, vocal::Scale, vocal::NoteC + 12);
}
void VocalProcessor::getStateInformation(juce::MemoryBlock& destination) {
    vocal::Values snapshot;
    {
        std::lock_guard<std::mutex> lock(stateReaders);
        snapshot = (revision.load(std::memory_order_acquire) & 1u) != 0 ? recallValues : values();
    }
    juce::ValueTree state("VocalPlaygroundState");
    state.setProperty("schema", 2, nullptr);
    for (std::size_t i = 0; i < vocal::Count; ++i) {
        juce::ValueTree parameter("PARAM");
        parameter.setProperty("id", vocal::specs()[i].id, nullptr);
        parameter.setProperty("value", snapshot[i], nullptr);
        state.addChild(parameter, -1, nullptr);
    }
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destination);
}
void VocalProcessor::setStateInformation(const void* data, int bytes) {
    if (!data || bytes <= 0 || bytes > 1024 * 1024) return;
    auto xml = getXmlFromBinary(data, bytes);
    if (!xml || !xml->hasTagName("VocalPlaygroundState")) return;
    const auto state = juce::ValueTree::fromXml(*xml);
    const auto schema = static_cast<int>(state.getProperty("schema", 0));
    if (schema != 1 && schema != 2) return;
    const auto count = schema == 1 ? static_cast<std::size_t>(vocal::NoteC + 12) : static_cast<std::size_t>(vocal::Count);
    if (state.getNumChildren() != static_cast<int>(count)) return;
    auto next = vocal::defaults();
    std::array<bool, vocal::Count> seen {};
    for (const auto& child : state) {
        if (!child.hasType("PARAM") || !child.hasProperty("id") || !child.hasProperty("value")) return;
        const auto id = child.getProperty("id").toString();
        std::size_t index = 0;
        while (index < count && id != vocal::specs()[index].id) ++index;
        if (index == count || seen[index]) return;
        const auto rawValue = child.getProperty("value").toString();
        // XML represents numbers as strings; reject malformed values instead of
        // silently treating arbitrary text as zero.
        const auto utf8 = rawValue.toUTF8();
        char* end = nullptr;
        const auto value = std::strtof(utf8.getAddress(), &end);
        if (end == utf8.getAddress() || *end != '\0' || !std::isfinite(value)) return;
        next[index] = vocal::sanitize(index, value); seen[index] = true;
    }
    if (schema == 1) { next[vocal::Amount] /= 4.f; next[vocal::SynthHold] = 0; next[vocal::SynthRelease] = 45; }
    publish(next, 0, vocal::Count, false);
    telemetry.store(0); telemetrySerial.fetch_add(1);
}
juce::AudioProcessorEditor* VocalProcessor::createEditor() { return new VocalEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VocalProcessor(); }
