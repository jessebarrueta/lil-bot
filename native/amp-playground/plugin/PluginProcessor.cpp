#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "CameraCompanion.h"
#include "PresetFile.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
static_assert(std::atomic<std::uint64_t>::is_always_lock_free,
              "Pitch telemetry must remain lock-free on every supported plug-in target");
static_assert(sizeof(float) == sizeof(std::uint32_t), "Pitch telemetry requires 32-bit floats");

std::uint64_t packPitchReading(amp::PitchReading reading) noexcept {
    if (!std::isfinite(reading.frequency) || reading.frequency <= 0.f
        || !std::isfinite(reading.confidence) || reading.confidence <= 0.f) return 0;
    std::uint32_t frequencyBits = 0;
    std::memcpy(&frequencyBits, &reading.frequency, sizeof(frequencyBits));
    const auto target = reading.targetNote >= 0 && reading.targetNote <= 127 ? reading.targetNote + 1 : 0;
    const auto confidence = std::clamp(std::lround(std::clamp(reading.confidence, 0.f, 1.f) * 255.f), 1l, 255l);
    return frequencyBits | (static_cast<std::uint64_t>(target) << 32)
        | (static_cast<std::uint64_t>(confidence) << 40);
}

amp::PitchReading unpackPitchReading(std::uint64_t packed) noexcept {
    if (packed == 0) return {};
    amp::PitchReading reading;
    const auto frequencyBits = static_cast<std::uint32_t>(packed);
    std::memcpy(&reading.frequency, &frequencyBits, sizeof(reading.frequency));
    reading.targetNote = static_cast<int>((packed >> 32) & 0xffu) - 1;
    reading.confidence = static_cast<float>((packed >> 40) & 0xffu) / 255.f;
    return reading;
}

template <typename ValueAt>
bool correctionCanTarget(int side, int targetNote, ValueAt valueAt) noexcept {
    if (valueAt(amp::EffectsBypass) >= .5f
        || valueAt(amp::correctionIndex(side, amp::CorrectionEnabled)) < .5f
        || valueAt(amp::sideIndex(side, amp::PitchMix)) <= 0.f
        || valueAt(amp::correctionIndex(side, amp::CorrectionAmount)) <= 0.f) return false;
    if (targetNote >= 0) return valueAt(amp::correctionNoteIndex(side, targetNote % 12)) >= .5f;
    for (int note = 0; note < 12; ++note)
        if (valueAt(amp::correctionNoteIndex(side, note)) >= .5f) return true;
    return false;
}

juce::StringArray choicesFor(std::size_t index) {
    if (index == amp::ToneMode) return { "Single", "Blend" };
    if (index >= 3 && index < 53) {
        const auto local = (index - 3) % amp::sideParameterCount;
        if (local == amp::DelayDivision) return { "1/16", "1/8", "Dotted 1/8", "1/4", "Dotted 1/4", "1/2" };
        if (local == amp::SynthWave || local == amp::SynthWave2) return { "Saw", "Square", "Triangle", "Sine" };
    }
    return {};
}

juce::ValueTree saveSnapshot(const juce::Identifier& type, const amp::Snapshot& snapshot) {
    juce::ValueTree tree(type);
    tree.setProperty("order", static_cast<int>(amp::encodeOrder(snapshot.order)), nullptr);
    const auto& specs = amp::parameterSpecs();
    for (std::size_t i = 0; i < amp::parameterCount; ++i) {
        juce::ValueTree p("P");
        p.setProperty("id", specs[i].id, nullptr);
        p.setProperty("value", amp::sanitizeValue(i, snapshot.values[i]), nullptr);
        tree.addChild(p, -1, nullptr);
    }
    return tree;
}

amp::Snapshot loadSnapshot(const juce::ValueTree& tree) {
    amp::Snapshot snapshot { amp::defaultValues(), amp::defaultOrder };
    if (!tree.isValid()) return snapshot;
    snapshot.order = amp::decodeOrder(static_cast<std::uint32_t>(static_cast<int>(tree.getProperty("order", static_cast<int>(amp::encodeOrder(amp::defaultOrder))))));
    const auto& specs = amp::parameterSpecs();
    for (const auto& child : tree) {
        if (!child.hasType("P") || !child.hasProperty("id") || !child.hasProperty("value")) continue;
        const auto id = child.getProperty("id").toString();
        for (std::size_t i = 0; i < amp::parameterCount; ++i)
            if (id == specs[i].id) { snapshot.values[i] = amp::sanitizeValue(i, static_cast<float>(child.getProperty("value"))); break; }
    }
    return snapshot;
}
}

juce::AudioProcessorValueTreeState::ParameterLayout AmpAudioProcessor::makeParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout result;
    const auto& specs = amp::parameterSpecs();
    for (std::size_t i = 0; i < amp::parameterCount; ++i) {
        const auto& s = specs[i];
        const juce::ParameterID id { s.id, i < amp::legacyParameterCount ? 1
            : i < amp::preCorrectionParameterCount ? 2 : 3 }; // Never renumber/remove released IDs or AU version hints.
        if (s.kind == amp::ParameterKind::Boolean) {
            result.add(std::make_unique<juce::AudioParameterBool>(id, s.name, s.defaultValue > .5f));
        } else if (s.kind == amp::ParameterKind::Choice) {
            result.add(std::make_unique<juce::AudioParameterChoice>(id, s.name, choicesFor(i), static_cast<int>(s.defaultValue)));
        } else if (s.kind == amp::ParameterKind::Integer) {
            result.add(std::make_unique<juce::AudioParameterInt>(id, s.name, static_cast<int>(s.minimum), static_cast<int>(s.maximum), static_cast<int>(s.defaultValue)));
        } else {
            juce::NormalisableRange<float> range(s.minimum, s.maximum);
            if (s.logarithmic && s.minimum > 0) range.setSkewForCentre(std::sqrt(s.minimum * s.maximum));
            const auto attributes = juce::AudioParameterFloatAttributes().withLabel(s.unit);
            result.add(std::make_unique<juce::AudioParameterFloat>(id, s.name, range, s.defaultValue, attributes));
        }
    }
    return result;
}

AmpAudioProcessor::AmpAudioProcessor()
    : AudioProcessor(BusesProperties().withInput("Guitar", juce::AudioChannelSet::stereo(), true)
                                     .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "PARAMETERS", makeParameterLayout()) {
    const auto& specs = amp::parameterSpecs();
    for (std::size_t i = 0; i < amp::parameterCount; ++i) rawParameters[i] = parameters.getRawParameterValue(specs[i].id);
    const auto& factory = amp::factoryPresets();
    for (std::size_t i = 0; i < slots.size(); ++i) slots[i] = { factory[i].snapshot, factory[i].name };
    appliedSnapshot = readSnapshot();
    namedSnapshot = recallSnapshot = appliedSnapshot;
    companion = std::make_unique<CameraCompanion>([this](int command) { applyPerformanceControl(command); });
}

AmpAudioProcessor::~AmpAudioProcessor() = default;

CameraCompanion& AmpAudioProcessor::cameraCompanion() noexcept { return *companion; }

bool AmpAudioProcessor::isStudio() const noexcept {
#if AMP_STUDIO
    return true;
#else
    return false;
#endif
}

const juce::String AmpAudioProcessor::getName() const { return isStudio() ? "Amp Playground Studio" : "Amp Playground Live"; }

bool AmpAudioProcessor::isBusesLayoutSupported(const BusesLayout& layout) const {
    const auto in = layout.getMainInputChannelSet(), out = layout.getMainOutputChannelSet();
    return (in == juce::AudioChannelSet::mono() && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo()))
        || (in == juce::AudioChannelSet::stereo() && out == juce::AudioChannelSet::stereo());
}

void AmpAudioProcessor::prepareToPlay(double rate, int maximumBlock) {
    currentRate = std::isfinite(rate) && rate >= 8000.0 ? rate : 48000.0;
    diagnosticRate.store(currentRate, std::memory_order_relaxed);
    diagnosticBlock.store(maximumBlock, std::memory_order_relaxed);
    engine.prepare(currentRate, std::max(256, maximumBlock), isStudio() ? amp::Mode::Studio : amp::Mode::Live);
    appliedSnapshot = readSnapshot();
    engine.applySnapshot(appliedSnapshot);
    engine.reset(); // Initialize transport from the restored sound, without a performance crossfade.
    lastCommandSerial = commandSerial.load(std::memory_order_acquire);
    setLatencySamples(engine.latencySamples());
    for (auto& delay : hostBypassDelay) delay.assign(static_cast<std::size_t>(getLatencySamples()) + 1, 0.f);
    bypassWritePosition = 0;
    hostBypassMix = 0.f;
    prepared = true;
    inputPeak.store(0.f);
    outputPeak.store(0.f);
    for (auto& frequency : trackedFrequency) frequency.store(0.f, std::memory_order_relaxed);
    clearPitchReadings();
}

void AmpAudioProcessor::releaseResources() { prepared = false; reset(); }

void AmpAudioProcessor::reset() {
    engine.reset();
    for (auto& delay : hostBypassDelay) std::fill(delay.begin(), delay.end(), 0.f);
    bypassWritePosition = 0;
    hostBypassMix = 0.f;
    inputPeak.store(0.f, std::memory_order_relaxed);
    outputPeak.store(0.f, std::memory_order_relaxed);
    for (auto& frequency : trackedFrequency) frequency.store(0.f, std::memory_order_relaxed);
    clearPitchReadings();
}

void AmpAudioProcessor::clearPitchReadings() noexcept {
    for (auto& reading : pitchReadings) reading.store(0, std::memory_order_release);
    pitchReadingSerial.fetch_add(1, std::memory_order_release);
}

amp::Snapshot AmpAudioProcessor::readSnapshot() const noexcept {
    amp::Snapshot s;
    for (std::size_t i = 0; i < amp::parameterCount; ++i) s.values[i] = amp::sanitizeValue(i, rawParameters[i]->load(std::memory_order_relaxed));
    s.order = getStageOrder();
    return s;
}

void AmpAudioProcessor::processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) { process(audio, false); }
void AmpAudioProcessor::processBlockBypassed(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) { process(audio, true); }

void AmpAudioProcessor::process(juce::AudioBuffer<float>& audio, bool hostBypassed) {
    juce::ScopedNoDenormals noDenormals;
    const int count = audio.getNumSamples();
    const int channels = std::min(2, std::min(audio.getNumChannels(), getTotalNumOutputChannels()));
    if (!prepared || channels == 0 || getTotalNumInputChannels() == 0 || count == 0) {
        audio.clear();
        clearPitchReadings();
        return;
    }
    for (int ch = channels; ch < audio.getNumChannels(); ++ch) audio.clear(ch, 0, count);
    if (getTotalNumInputChannels() == 1 && channels == 2) audio.copyFrom(1, 0, audio, 0, 0, count);
    std::array<bool, 2> monitoring {};
    for (int side = 0; side < 2; ++side) {
        monitoring[static_cast<std::size_t>(side)] = isStudio() && !hostBypassed
            && pitchMonitorEnabled[static_cast<std::size_t>(side)].load(std::memory_order_acquire);
        engine.setPitchMonitorEnabled(side, monitoring[static_cast<std::size_t>(side)]);
    }

    // One bounded read attempt: concurrent complete recall keeps the prior snapshot for this block.
    const auto before = commandSerial.load(std::memory_order_acquire);
    if ((before & 1u) == 0u) {
        const auto next = readSnapshot();
        // Complete data reads before checking the publication counter again,
        // including on weakly ordered Apple-silicon CPUs.
        std::atomic_thread_fence(std::memory_order_acquire);
        if (commandSerial.load(std::memory_order_acquire) == before) {
            if (lastCommandSerial != before) engine.applySnapshot(next);
            else {
                engine.setParameters(next.values);
                if (next.order != appliedSnapshot.order) engine.setOrder(next.order);
            }
            lastCommandSerial = before;
            appliedSnapshot = next;
        }
    }
    double bpm = 0.0; // Missing host tempo selects the manual echo time.
    if (auto* playhead = getPlayHead())
        if (const auto position = playhead->getPosition())
            if (const auto hostBpm = position->getBpm(); hostBpm && std::isfinite(*hostBpm) && *hostBpm > 0.0) bpm = *hostBpm;

    float inPeak = 0.f, outPeak = 0.f;
    constexpr int quantum = 256;
    std::array<std::array<float, quantum>, 2> dry {};
    const float bypassStep = 1.f / static_cast<float>(currentRate * .012);
    for (int offset = 0; offset < count; offset += quantum) {
        const auto n = std::min(quantum, count - offset);
        for (int sample = 0; sample < n; ++sample) {
            const int read = (bypassWritePosition + 1) % static_cast<int>(hostBypassDelay[0].size());
            for (int ch = 0; ch < channels; ++ch) {
                auto& input = audio.getWritePointer(ch)[offset + sample];
                input = std::isfinite(input) ? std::clamp(input, -64.f, 64.f) : 0.f;
                inPeak = std::max(inPeak, std::abs(input));
                hostBypassDelay[ch][static_cast<std::size_t>(bypassWritePosition)] = input;
                dry[ch][static_cast<std::size_t>(sample)] = hostBypassDelay[ch][static_cast<std::size_t>(read)];
            }
            bypassWritePosition = read;
        }
        float* pointers[] = { audio.getWritePointer(0) + offset, channels > 1 ? audio.getWritePointer(1) + offset : nullptr };
        engine.process(pointers, channels, n, bpm);
        for (int sample = 0; sample < n; ++sample) {
            hostBypassMix = hostBypassed ? std::min(1.f, hostBypassMix + bypassStep) : std::max(0.f, hostBypassMix - bypassStep);
            for (int ch = 0; ch < channels; ++ch) {
                auto& output = pointers[ch][sample];
                output = (1.f - hostBypassMix) * output + hostBypassMix * dry[ch][static_cast<std::size_t>(sample)];
                if (!std::isfinite(output)) output = 0.f;
                outPeak = std::max(outPeak, std::abs(output));
            }
        }
    }
    inputPeak.store(std::max(inPeak, inputPeak.load(std::memory_order_relaxed) * .92f), std::memory_order_relaxed);
    outputPeak.store(std::max(outPeak, outputPeak.load(std::memory_order_relaxed) * .92f), std::memory_order_relaxed);
    for (int side = 0; side < 2; ++side) trackedFrequency[side].store(engine.trackingFrequency(side), std::memory_order_relaxed);
    for (int side = 0; side < 2; ++side) {
        amp::PitchReading reading;
        if (monitoring[static_cast<std::size_t>(side)]) {
            reading = engine.pitchReading(side);
            if (!correctionCanTarget(side, reading.targetNote, [this](std::size_t index) noexcept { return appliedSnapshot.values[index]; }))
                reading.targetNote = -1;
        }
        pitchReadings[static_cast<std::size_t>(side)].store(packPitchReading(reading), std::memory_order_release);
    }
    pitchReadingSerial.fetch_add(1, std::memory_order_release);
}

namespace {
bool sameTone(const amp::Snapshot& a, const amp::Snapshot& b) noexcept {
    if (a.order != b.order) return false;
    for (std::size_t i = 0; i < amp::parameterCount; ++i) {
        if (i == amp::OutputGain || i == amp::EffectsBypass) continue;
        const auto& spec = amp::parameterSpecs()[i];
        const float tolerance = std::max(1e-5f, (spec.maximum - spec.minimum) * 1e-6f);
        if (std::abs(a.values[i] - b.values[i]) > tolerance) return false;
    }
    return true;
}
}

void AmpAudioProcessor::publishSnapshot(const amp::Snapshot& source, const juce::String& name, int slot, bool replaceSlot) {
    {
        std::lock_guard<std::mutex> writer(publicationMutex);
        amp::Snapshot snapshot = source;
        for (std::size_t i = 0; i < amp::parameterCount; ++i) snapshot.values[i] = amp::sanitizeValue(i, snapshot.values[i]);
        if (!amp::validOrder(snapshot.order)) snapshot.order = amp::defaultOrder;
        commandSerial.fetch_add(1, std::memory_order_acq_rel);
        {
            std::lock_guard<std::mutex> metadata(stateMutex);
            recallSnapshot = namedSnapshot = snapshot;
            presetName = name.substring(0, 80);
            if (replaceSlot && slot >= 0 && slot < static_cast<int>(slots.size()))
                slots[static_cast<std::size_t>(slot)] = { snapshot, presetName };
            selectedSlot.store(slot);
            editingSlot.store(slot, std::memory_order_release);
        }
        // Do not hold the metadata/state-reader mutex across external host callbacks.
        // Some hosts synchronously request a state snapshot from these notifications.
        const auto& specs = amp::parameterSpecs();
        for (std::size_t i = 0; i < amp::parameterCount; ++i) {
            auto* parameter = parameters.getParameter(specs[i].id);
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost(parameter->convertTo0to1(snapshot.values[i]));
            parameter->endChangeGesture();
        }
        orderBits.store(amp::encodeOrder(snapshot.order), std::memory_order_release);
        commandSerial.fetch_add(1, std::memory_order_release);
    }
    updateHostDisplay(juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged(true));
}

void AmpAudioProcessor::recallFactoryPreset(int index) {
    const auto& factory = amp::factoryPresets();
    if (index < 0 || index >= static_cast<int>(factory.size())) return;
    auto snapshot = factory[static_cast<std::size_t>(index)].snapshot;
    snapshot.values[amp::OutputGain] = rawParameters[amp::OutputGain]->load();
    snapshot.values[amp::EffectsBypass] = rawParameters[amp::EffectsBypass]->load();
    publishSnapshot(snapshot, factory[static_cast<std::size_t>(index)].name, -1);
}

void AmpAudioProcessor::chooseFactoryForEditingSlot(int index) {
    const auto* messages = juce::MessageManager::getInstanceWithoutCreating();
    if (messages == nullptr || !messages->isThisTheMessageThread()) return;
    const auto& factory = amp::factoryPresets();
    if (index < 0 || index >= static_cast<int>(factory.size())) return;
    const auto editing = getEditingSlot();
    auto snapshot = factory[static_cast<std::size_t>(index)].snapshot;
    const juce::String name(factory[static_cast<std::size_t>(index)].name);
    snapshot.values[amp::OutputGain] = rawParameters[amp::OutputGain]->load();
    snapshot.values[amp::EffectsBypass] = rawParameters[amp::EffectsBypass]->load();
    publishSnapshot(snapshot, name, editing, true);
}

void AmpAudioProcessor::recordEditorParameterEdit(std::size_t index, float physicalValue) {
    if (index >= amp::parameterCount || index == amp::OutputGain || index == amp::EffectsBypass) return;
    const auto* messages = juce::MessageManager::getInstanceWithoutCreating();
    if (messages == nullptr || !messages->isThisTheMessageThread()) return;
    {
        std::lock_guard<std::mutex> writer(publicationMutex);
        std::lock_guard<std::mutex> metadata(stateMutex);
        const auto editing = editingSlot.load(std::memory_order_acquire);
        if (editing < 0 || editing >= static_cast<int>(slots.size())) return;
        auto& slot = slots[static_cast<std::size_t>(editing)];
        slot.snapshot.values[index] = amp::sanitizeValue(index, physicalValue);
        namedSnapshot = slot.snapshot;
        selectedSlot.store(editing);
    }
    updateHostDisplay(juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged(true));
}

void AmpAudioProcessor::storeSlot(int index) {
    if (index < 0 || index >= static_cast<int>(slots.size())) return;
    {
        std::lock_guard<std::mutex> writer(publicationMutex);
        std::lock_guard<std::mutex> lock(stateMutex);
        const auto current = readSnapshot();
        slots[static_cast<std::size_t>(index)] = { current, presetName.substring(0, 80) };
        namedSnapshot = current;
        selectedSlot.store(index);
        editingSlot.store(index, std::memory_order_release);
    }
    updateHostDisplay(juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged(true));
}

void AmpAudioProcessor::recallSlot(int index) {
    if (index < 0 || index >= static_cast<int>(slots.size())) return;
    Slot saved;
    { std::lock_guard<std::mutex> lock(stateMutex); saved = slots[static_cast<std::size_t>(index)]; }
    saved.snapshot.values[amp::OutputGain] = rawParameters[amp::OutputGain]->load();
    saved.snapshot.values[amp::EffectsBypass] = rawParameters[amp::EffectsBypass]->load();
    publishSnapshot(saved.snapshot, saved.name, index);
}

bool AmpAudioProcessor::applyPerformanceControl(int command) {
    if (command < 0 || command > static_cast<int>(slots.size())) return false;
    const auto* messages = juce::MessageManager::getInstanceWithoutCreating();
    if (messages == nullptr || !messages->isThisTheMessageThread()) return false;

    if (command == 0) {
        std::lock_guard<std::mutex> writer(publicationMutex);
        auto* parameter = parameters.getParameter(amp::parameterSpecs()[amp::EffectsBypass].id);
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(1.f);
        parameter->endChangeGesture();
    } else {
        const auto index = static_cast<std::size_t>(command - 1);
        Slot saved;
        { std::lock_guard<std::mutex> lock(stateMutex); saved = slots[index]; }
        saved.snapshot.values[amp::OutputGain] = rawParameters[amp::OutputGain]->load();
        saved.snapshot.values[amp::EffectsBypass] = 0.f;
        publishSnapshot(saved.snapshot, saved.name, command - 1);
    }
    performanceCommandSerial.fetch_add(1, std::memory_order_release);
    return true;
}

bool AmpAudioProcessor::importPresetFile(const juce::String& json, bool expectBank, juce::String& message) {
    const auto* messages = juce::MessageManager::getInstanceWithoutCreating();
    if (messages == nullptr || !messages->isThisTheMessageThread()) {
        message = "Import sounds from the plug-in editor.";
        return false;
    }
    amp::presetfile::Document document;
    const auto result = amp::presetfile::parse(json, document);
    if (result.failed()) { message = result.getErrorMessage(); return false; }
    if (document.isBank != expectBank) {
        message = expectBank ? "This is a single sound. Use Import sound."
                             : "This is a five-slot bank. Use Import bank.";
        return false;
    }
    if (document.isBank) {
        std::array<Slot, 5> replacement;
        for (std::size_t i = 0; i < replacement.size(); ++i)
            replacement[i] = { document.tones[i].snapshot, document.tones[i].name };
        {
            // Publish the complete bank together. The current sound and route keep playing.
            std::lock_guard<std::mutex> writer(publicationMutex);
            std::lock_guard<std::mutex> metadata(stateMutex);
            slots = std::move(replacement);
            bankName = document.name;
            selectedSlot.store(-1);
            editingSlot.store(-1, std::memory_order_release);
        }
        updateHostDisplay(juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged(true));
        message = "Imported " + document.name + ". Choose a slot to hear it.";
    } else {
        auto snapshot = document.tones.front().snapshot;
        const auto editing = getEditingSlot();
        snapshot.values[amp::OutputGain] = rawParameters[amp::OutputGain]->load();
        snapshot.values[amp::EffectsBypass] = rawParameters[amp::EffectsBypass]->load();
        publishSnapshot(snapshot, document.tones.front().name, editing, true);
        message = "Imported " + document.tones.front().name
            + (editing >= 0 ? ". Saved in preset tab " + juce::String(editing + 1) + "."
                            : ". Store to a slot to keep it in your bank.");
    }
    performanceCommandSerial.fetch_add(1, std::memory_order_release);
    const auto note = amp::presetfile::compatibilityNote(document, isStudio() ? amp::Mode::Studio : amp::Mode::Live);
    if (note.isNotEmpty()) message += " " + note;
    return true;
}

juce::String AmpAudioProcessor::exportPresetFile(const juce::String& name, bool bank, juce::String& error) const {
    amp::presetfile::Document document;
    document.isBank = bank;
    document.name = name; // Validate before trimming so control characters cannot disappear.
    document.origin = amp::presetfile::nativeOrigin(isStudio());
    {
        std::lock_guard<std::mutex> metadata(stateMutex);
        if (bank) {
            for (const auto& slot : slots) document.tones.push_back({ slot.name, slot.snapshot });
        } else {
            const auto current = (commandSerial.load(std::memory_order_acquire) & 1u) ? recallSnapshot : readSnapshot();
            document.tones.push_back({ document.name, current });
        }
    }
    juce::String json;
    const auto result = amp::presetfile::write(document, json);
    error = result.failed() ? result.getErrorMessage() : juce::String();
    return result.wasOk() ? json : juce::String();
}

bool AmpAudioProcessor::renameCurrentPreset(const juce::String& name, juce::String& message) {
    const auto* messages = juce::MessageManager::getInstanceWithoutCreating();
    if (messages == nullptr || !messages->isThisTheMessageThread()) {
        message = "Rename sounds from the plug-in editor.";
        return false;
    }
    juce::String error;
    if (exportPresetFile(name, false, error).isEmpty()) { message = error; return false; }
    {
        std::lock_guard<std::mutex> writer(publicationMutex);
        std::lock_guard<std::mutex> metadata(stateMutex);
        presetName = amp::presetfile::trimName(name);
        const auto editing = editingSlot.load(std::memory_order_acquire);
        if (editing >= 0 && editing < static_cast<int>(slots.size())) {
            auto& slot = slots[static_cast<std::size_t>(editing)];
            slot.name = presetName;
            namedSnapshot = slot.snapshot;
            selectedSlot.store(editing);
        } else {
            namedSnapshot = readSnapshot();
            selectedSlot.store(-1);
        }
    }
    performanceCommandSerial.fetch_add(1, std::memory_order_release);
    updateHostDisplay(juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged(true));
    message = "Named " + amp::presetfile::trimName(name)
        + (getEditingSlot() >= 0 ? ". Saved in this preset tab." : ". Store to a slot to update your bank.");
    return true;
}

juce::String AmpAudioProcessor::getBankName() const {
    std::lock_guard<std::mutex> metadata(stateMutex);
    return bankName;
}

juce::String AmpAudioProcessor::getDiagnosticReport() const {
    const auto camera = companion->getState();
    juce::String report;
    report << "Amp Playground diagnostic report\n"
           << "Version: 0.1.0-alpha.8\n"
           << "Product: " << getName() << "\n"
           << "OS: " << juce::SystemStats::getOperatingSystemName() << "\n"
           << "Host: " << juce::PluginHostType().getHostDescription() << "\n"
           << "Sample rate: " << juce::String(diagnosticRate.load(std::memory_order_relaxed), 0) << " Hz\n"
           << "Maximum block: " << diagnosticBlock.load(std::memory_order_relaxed) << " samples\n"
           << "Reported latency: " << getLatencySamples() << " samples\n"
           << "Companion: " << (camera.connected ? "connected" : camera.enabled ? "waiting" : "off") << "\n"
           << "Camera: " << camera.cameraState << "\n";
    return report;
}

juce::String AmpAudioProcessor::getSlotName(int index) const {
    if (index < 0 || index >= static_cast<int>(slots.size())) return {};
    std::lock_guard<std::mutex> lock(stateMutex);
    return slots[static_cast<std::size_t>(index)].name;
}
amp::Order AmpAudioProcessor::getStageOrder() const noexcept { return amp::decodeOrder(orderBits.load(std::memory_order_acquire)); }
void AmpAudioProcessor::moveStage(int from, int to) {
    moveStageImpl(from, to, 0, nullptr);
}
bool AmpAudioProcessor::tryMoveStage(int from, int to, std::uint64_t expectedRevision, const amp::Order& expectedOrder) {
    return moveStageImpl(from, to, expectedRevision, &expectedOrder);
}
bool AmpAudioProcessor::moveStageImpl(int from, int to, std::uint64_t expectedRevision, const amp::Order* expectedOrder) {
    if (from < 0 || from >= 8 || to < 0 || to >= 8 || from == to) return false;
    {
        std::lock_guard<std::mutex> writer(publicationMutex);
        auto order = getStageOrder();
        // Host state may be restored from another thread between the editor's
        // last drag check and this call. Validate and publish under the same lock.
        if (expectedOrder != nullptr && ((expectedRevision & 1u) != 0u
            || commandSerial.load(std::memory_order_acquire) != expectedRevision
            || order != *expectedOrder)) return false;
        const auto stage = order[static_cast<std::size_t>(from)];
        if (from < to) for (int i = from; i < to; ++i) order[static_cast<std::size_t>(i)] = order[static_cast<std::size_t>(i + 1)];
        else for (int i = from; i > to; --i) order[static_cast<std::size_t>(i)] = order[static_cast<std::size_t>(i - 1)];
        order[static_cast<std::size_t>(to)] = stage;
        orderBits.store(amp::encodeOrder(order), std::memory_order_release);
        std::lock_guard<std::mutex> metadata(stateMutex);
        const auto editing = editingSlot.load(std::memory_order_acquire);
        if (editing >= 0 && editing < static_cast<int>(slots.size())) {
            auto& slot = slots[static_cast<std::size_t>(editing)];
            slot.snapshot.order = order;
            namedSnapshot = slot.snapshot;
            selectedSlot.store(editing);
        } else selectedSlot.store(-1);
    }
    updateHostDisplay(juce::AudioProcessor::ChangeDetails().withNonParameterStateChanged(true));
    return true;
}
juce::String AmpAudioProcessor::getPresetName() const {
    std::lock_guard<std::mutex> lock(stateMutex);
    const auto current = (commandSerial.load(std::memory_order_acquire) & 1u) ? recallSnapshot : readSnapshot();
    return presetName + (sameTone(current, namedSnapshot) ? "" : " *");
}
int AmpAudioProcessor::getSelectedSlot() const {
    std::lock_guard<std::mutex> lock(stateMutex);
    const auto current = (commandSerial.load(std::memory_order_acquire) & 1u) ? recallSnapshot : readSnapshot();
    return sameTone(current, namedSnapshot) ? selectedSlot.load() : -1;
}
float AmpAudioProcessor::getTrackedFrequency(int side) const noexcept { return side >= 0 && side < 2 ? trackedFrequency[side].load(std::memory_order_relaxed) : 0.f; }

void AmpAudioProcessor::setPitchMonitorEnabled(int side, bool enabled) noexcept {
    if (side >= 0 && side < 2)
        pitchMonitorEnabled[static_cast<std::size_t>(side)].store(isStudio() && enabled, std::memory_order_release);
}

amp::PitchReading AmpAudioProcessor::getPitchReading(int side) const noexcept {
    if (side < 0 || side >= 2 || !isStudio()
        || !pitchMonitorEnabled[static_cast<std::size_t>(side)].load(std::memory_order_acquire)) return {};
    auto reading = unpackPitchReading(pitchReadings[static_cast<std::size_t>(side)].load(std::memory_order_acquire));
    // Hide a now-disabled target even if the host has stopped audio callbacks.
    if (!correctionCanTarget(side, reading.targetNote, [this](std::size_t index) noexcept { return rawParameters[index]->load(std::memory_order_relaxed); }))
        reading.targetNote = -1;
    return reading;
}

void AmpAudioProcessor::getStateInformation(juce::MemoryBlock& destination) {
    std::lock_guard<std::mutex> lock(stateMutex);
    juce::ValueTree state("AMP_PLAYGROUND_NATIVE_STATE");
    state.setProperty("schema", 1, nullptr);
    state.setProperty("name", presetName, nullptr);
    state.setProperty("bankName", bankName, nullptr);
    state.setProperty("selectedSlot", selectedSlot.load(), nullptr);
    state.setProperty("editingSlot", editingSlot.load(std::memory_order_acquire), nullptr);
    const auto current = (commandSerial.load(std::memory_order_acquire) & 1u) ? recallSnapshot : readSnapshot();
    state.addChild(saveSnapshot("CURRENT", current), -1, nullptr);
    state.addChild(saveSnapshot("NAMED", namedSnapshot), -1, nullptr);
    for (std::size_t i = 0; i < slots.size(); ++i) {
        auto slot = saveSnapshot("SLOT", slots[i].snapshot);
        slot.setProperty("index", static_cast<int>(i), nullptr);
        slot.setProperty("name", slots[i].name, nullptr);
        state.addChild(slot, -1, nullptr);
    }
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destination);
}

void AmpAudioProcessor::setStateInformation(const void* data, int size) {
    if (data == nullptr || size <= 0 || size > 1024 * 1024) return;
    const auto xml = getXmlFromBinary(data, size);
    if (xml == nullptr || !xml->hasTagName("AMP_PLAYGROUND_NATIVE_STATE")) return;
    const auto state = juce::ValueTree::fromXml(*xml);
    if (static_cast<int>(state.getProperty("schema", 0)) != 1 || !state.getChildWithName("CURRENT").isValid()) return;
    const auto snapshot = loadSnapshot(state.getChildWithName("CURRENT"));
    std::lock_guard<std::mutex> writer(publicationMutex);
    commandSerial.fetch_add(1, std::memory_order_acq_rel);
    {
        std::lock_guard<std::mutex> metadata(stateMutex);
        recallSnapshot = snapshot;
        namedSnapshot = state.getChildWithName("NAMED").isValid() ? loadSnapshot(state.getChildWithName("NAMED")) : snapshot;
        presetName = state.getProperty("name", "Restored tone").toString().substring(0, 80);
        bankName = amp::presetfile::trimName(state.getProperty("bankName", "Performance bank").toString()).substring(0, 40);
        if (bankName.isEmpty()) bankName = "Performance bank";
        selectedSlot.store(std::clamp(static_cast<int>(state.getProperty("selectedSlot", -1)), -1, 4));
        // Older sessions have no editing tab; keep their current sound detached.
        editingSlot.store(std::clamp(static_cast<int>(state.getProperty("editingSlot", -1)), -1, 4), std::memory_order_release);
        for (const auto& child : state) {
            if (!child.hasType("SLOT")) continue;
            const int index = static_cast<int>(child.getProperty("index", -1));
            if (index >= 0 && index < static_cast<int>(slots.size())) slots[static_cast<std::size_t>(index)] = { loadSnapshot(child), child.getProperty("name", "Stored tone").toString().substring(0, 80) };
        }
    }
    auto parameterState = parameters.copyState();
    const auto& specs = amp::parameterSpecs();
    for (std::size_t i = 0; i < amp::parameterCount; ++i) {
        auto child = parameterState.getChildWithProperty("id", specs[i].id);
        if (child.isValid()) child.setProperty("value", snapshot.values[i], nullptr);
    }
    parameters.replaceState(parameterState);
    orderBits.store(amp::encodeOrder(snapshot.order), std::memory_order_release);
    commandSerial.fetch_add(1, std::memory_order_release);
}

juce::AudioProcessorEditor* AmpAudioProcessor::createEditor() { return new AmpAudioProcessorEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AmpAudioProcessor(); }
