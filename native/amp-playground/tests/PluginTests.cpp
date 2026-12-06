#include "PluginProcessor.h"
#include "PresetFile.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>
#include <thread>
#include <utility>

namespace {
void check(bool condition, const char* description) { if (!condition) throw std::runtime_error(description); }
void set(AmpAudioProcessor& processor, std::size_t index, float value) {
    auto* p = processor.parameters.getParameter(amp::parameterSpecs()[index].id);
    p->setValueNotifyingHost(p->convertTo0to1(value));
}
float get(AmpAudioProcessor& processor, std::size_t index) { return processor.parameters.getRawParameterValue(amp::parameterSpecs()[index].id)->load(); }

void parameterContract() {
    AmpAudioProcessor processor;
    check(processor.getParameters().size() == 95, "Expected the released 65 parameters plus 30 appended correction controls");
    std::set<juce::String> ids;
    for (const auto& spec : amp::parameterSpecs()) {
        auto* parameter = processor.parameters.getParameter(spec.id);
        check(parameter != nullptr && parameter->isAutomatable(), "Missing automatable native parameter");
        check(ids.insert(parameter->paramID).second, "Duplicate immutable parameter ID");
        const auto index = static_cast<std::size_t>(parameter->getParameterIndex());
        check(parameter->getVersionHint() == (index < amp::legacyParameterCount ? 1 : index < amp::preCorrectionParameterCount ? 2 : 3),
              "Released AU hints changed or appended correction controls do not use hint 3");
    }
    for (const auto& boundary : std::array<std::pair<const char*, int>, 14> {{
            { "morph", 0 }, { "output.gain", 1 }, { "effects.bypass", 2 },
            { "a.drive", 3 }, { "a.synth.glide", 27 }, { "b.drive", 28 },
            { "b.synth.glide", 52 }, { "gate.enabled", 53 }, { "compressor.makeup", 63 }, { "tone.mode", 64 },
            { "a.correction.enabled", 65 }, { "a.correction.note.b", 79 },
            { "b.correction.enabled", 80 }, { "b.correction.note.b", 94 } }})
        check(processor.parameters.getParameter(boundary.first)->getParameterIndex() == boundary.second,
              "Appending pitch correction changed an automation index");
    auto* mode = processor.parameters.getParameter("tone.mode");
    check(mode->getText(0.f, 32) == "Single" && mode->getText(1.f, 32) == "Blend",
          "Single/Blend automation uses the wrong values or labels");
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

void correctionStateAndSlots() {
    const auto defaults = amp::defaultValues();
    for (int side = 0; side < 2; ++side) {
        check(defaults[amp::correctionIndex(side, amp::CorrectionEnabled)] == 0.f
              && defaults[amp::correctionIndex(side, amp::CorrectionAmount)] == 1.f
              && defaults[amp::correctionIndex(side, amp::CorrectionSpeed)] == .05f,
              "Pitch correction defaults changed existing sounds");
        for (int note = 0; note < 12; ++note)
            check(defaults[amp::correctionNoteIndex(side, note)] == 1.f, "A default keyboard note is disabled");
    }
    for (const auto& preset : amp::factoryPresets())
        for (std::size_t i = amp::preCorrectionParameterCount; i < amp::parameterCount; ++i)
            check(preset.snapshot.values[i] == defaults[i], "A factory preset zero-initialized appended correction settings");

    AmpAudioProcessor processor;
    const auto edit = [&](std::size_t index, float value) {
        set(processor, index, value);
        processor.recordEditorParameterEdit(index, value);
    };
    processor.recallSlot(0);
    edit(amp::correctionIndex(0, amp::CorrectionEnabled), 1.f);
    edit(amp::correctionIndex(0, amp::CorrectionAmount), .63f);
    edit(amp::correctionIndex(0, amp::CorrectionSpeed), .125f);
    edit(amp::correctionIndex(1, amp::CorrectionEnabled), 1.f);
    for (int note = 0; note < 12; ++note) {
        edit(amp::correctionNoteIndex(0, note), note == 0 || note == 4 || note == 7 ? 1.f : 0.f);
        edit(amp::correctionNoteIndex(1, note), 0.f); // An empty allowed-note set is valid and means no correction.
    }
    processor.recallSlot(1);
    for (std::size_t i = amp::preCorrectionParameterCount; i < amp::parameterCount; ++i)
        check(std::abs(get(processor, i) - defaults[i]) < 1e-5f, "Editing a correction keyboard changed an unselected tab");
    edit(amp::correctionNoteIndex(1, 6), 0.f);
    processor.recallSlot(0);
    check(std::abs(get(processor, amp::correctionIndex(0, amp::CorrectionAmount)) - .63f) < 1e-5f
          && std::abs(get(processor, amp::correctionIndex(0, amp::CorrectionSpeed)) - .125f) < 1e-5f,
          "Correction amount or speed was lost when switching tabs");
    for (int note = 0; note < 12; ++note) {
        check(get(processor, amp::correctionNoteIndex(0, note)) == (note == 0 || note == 4 || note == 7 ? 1.f : 0.f),
              "The A keyboard was not retained independently");
        check(get(processor, amp::correctionNoteIndex(1, note)) == 0.f, "The empty B keyboard was not retained independently");
    }

    // Host automation changes the current sound while direct edits belong to the selected tab.
    set(processor, amp::correctionNoteIndex(0, 0), 0.f);
    set(processor, amp::correctionNoteIndex(1, 9), 1.f);
    set(processor, amp::correctionIndex(0, amp::CorrectionAmount), .2f);
    juce::MemoryBlock saved;
    processor.getStateInformation(saved);
    AmpAudioProcessor restored;
    restored.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    for (std::size_t i = amp::preCorrectionParameterCount; i < amp::parameterCount; ++i)
        check(std::abs(get(restored, i) - get(processor, i)) < 1e-5f, "Correction automation was lost on DAW session restore");
    restored.recallSlot(0);
    check(get(restored, amp::correctionNoteIndex(0, 0)) == 1.f
          && get(restored, amp::correctionNoteIndex(1, 9)) == 0.f
          && std::abs(get(restored, amp::correctionIndex(0, amp::CorrectionAmount)) - .63f) < 1e-5f,
          "DAW save captured correction automation over stored keyboard edits");
    restored.recallSlot(1);
    check(get(restored, amp::correctionNoteIndex(0, 6)) == 1.f
          && get(restored, amp::correctionNoteIndex(1, 6)) == 0.f,
          "Another tab's independent A/B keyboard edit was lost on session restore");

    const auto xml = juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
    check(xml != nullptr, "Could not create legacy correction session fixtures");
    for (const auto oldCount : { amp::legacyParameterCount, amp::preCorrectionParameterCount }) {
        auto legacy = juce::ValueTree::fromXml(*xml);
        for (auto snapshot : legacy)
            for (std::size_t i = oldCount; i < amp::parameterCount; ++i)
                snapshot.removeChild(snapshot.getChildWithProperty("id", amp::parameterSpecs()[i].id), nullptr);
        juce::MemoryBlock legacyBytes;
        juce::AudioProcessor::copyXmlToBinary(*legacy.createXml(), legacyBytes);
        restored.setStateInformation(legacyBytes.getData(), static_cast<int>(legacyBytes.getSize()));
        juce::MemoryBlock migratedBytes;
        restored.getStateInformation(migratedBytes);
        const auto migratedXml = juce::AudioProcessor::getXmlFromBinary(migratedBytes.getData(), static_cast<int>(migratedBytes.getSize()));
        check(migratedXml != nullptr, "Could not inspect migrated snapshots");
        for (const auto snapshot : juce::ValueTree::fromXml(*migratedXml))
            for (std::size_t i = amp::preCorrectionParameterCount; i < amp::parameterCount; ++i)
                check(std::abs(static_cast<float>(snapshot.getChildWithProperty("id", amp::parameterSpecs()[i].id).getProperty("value")) - defaults[i]) < 1e-5f,
                      "A legacy named, current, or slot snapshot retained a new correction value");
        for (int slot = -1; slot < 5; ++slot) {
            if (slot >= 0) restored.recallSlot(slot);
            for (std::size_t i = amp::preCorrectionParameterCount; i < amp::parameterCount; ++i)
                check(std::abs(get(restored, i) - defaults[i]) < 1e-5f, "A legacy current sound or tab did not migrate with correction off and all notes enabled");
        }
    }
}

void editablePresetTabs() {
    AmpAudioProcessor processor;
    check(processor.getEditingSlot() == -1, "A detached initial sound was assigned to a tab without choosing it");
    processor.recallSlot(0);
    check(processor.getEditingSlot() == 0, "Recalling a tab did not establish its editing identity");
    set(processor, amp::Morph, .36f);
    processor.recordEditorParameterEdit(amp::Morph, .36f);
    const float savedMorph = get(processor, amp::Morph);
    set(processor, amp::Morph, .87f); // Simulate host automation, with no editor-origin callback.
    set(processor, amp::sideIndex(0, amp::Drive), .74f);
    processor.recordEditorParameterEdit(amp::sideIndex(0, amp::Drive), .74f);
    set(processor, amp::ToneMode, 0.f);
    processor.recordEditorParameterEdit(amp::ToneMode, 0.f);
    set(processor, amp::sideIndex(1, amp::DelayFeedback), .71f);
    processor.recordEditorParameterEdit(amp::sideIndex(1, amp::DelayFeedback), .71f);
    processor.moveStage(0, 7);
    const auto savedOrder = processor.getStageOrder();
    juce::String message, error;
    check(processor.renameCurrentPreset("Saved single", message), "Active tab could not be renamed");
    check(processor.getEditingSlot() == 0 && processor.getSelectedSlot() == -1,
          "An automated current tone displaced its editing tab identity");
    processor.recallSlot(1);
    check(processor.getEditingSlot() == 1 && get(processor, amp::ToneMode) == 1.f,
          "Editing Single in one tab changed another tab");
    processor.recallSlot(0);
    check(get(processor, amp::ToneMode) == 0.f && get(processor, amp::Morph) == savedMorph,
          "Single mode was lost, or unrelated host Morph automation was captured in the tab");
    check(std::abs(get(processor, amp::sideIndex(0, amp::Drive)) - .74f) < 1e-5f
          && std::abs(get(processor, amp::sideIndex(1, amp::DelayFeedback)) - .71f) < 1e-5f,
          "Explicit edits or retained hidden chain settings were lost when switching tabs");
    check(processor.getStageOrder() == savedOrder && processor.getSlotName(0) == "Saved single",
          "Tab routing or name was not remembered");

    set(processor, amp::ToneMode, 1.f); // Automation changes the current sound, not the stored mode.
    juce::MemoryBlock bytes;
    processor.getStateInformation(bytes);
    AmpAudioProcessor restored;
    restored.setStateInformation(bytes.getData(), static_cast<int>(bytes.getSize()));
    check(restored.getEditingSlot() == 0 && get(restored, amp::ToneMode) == 1.f,
          "The editing tab or automated current mode was lost on DAW restore");
    restored.recallSlot(0);
    check(get(restored, amp::ToneMode) == 0.f, "DAW save captured automation over the stored Single mode");

    juce::MemoryBlock beforeRejected, afterRejected;
    restored.getStateInformation(beforeRejected);
    restored.recordEditorParameterEdit(amp::OutputGain, 0.f);
    restored.recordEditorParameterEdit(amp::EffectsBypass, 1.f);
    restored.recordEditorParameterEdit(amp::parameterCount, 1.f);
    std::thread worker([&] { restored.recordEditorParameterEdit(amp::ToneMode, 1.f); });
    worker.join();
    restored.getStateInformation(afterRejected);
    check(beforeRejected == afterRejected, "A monitoring, invalid, or worker-thread edit modified the bank");

    restored.chooseFactoryForEditingSlot(13);
    check(restored.getEditingSlot() == 0 && restored.getSlotName(0) == "Deep current",
          "Choosing a factory sound did not replace the current editing tab");
    set(processor, amp::ToneMode, 0.f);
    const auto singleFile = processor.exportPresetFile("Imported single", false, error);
    check(restored.importPresetFile(singleFile, false, message), "Could not import a sound into an editing tab");
    check(restored.getEditingSlot() == 0 && restored.getSlotName(0) == "Imported single" && get(restored, amp::ToneMode) == 0.f,
          "Explicit sound import did not replace the active tab");
    const auto bank = restored.exportPresetFile("Imported bank", true, error);
    const float playingMorph = get(restored, amp::Morph), playingMode = get(restored, amp::ToneMode);
    check(restored.importPresetFile(bank, true, message), "Could not import a tab bank");
    check(restored.getEditingSlot() == -1 && get(restored, amp::Morph) == playingMorph
          && get(restored, amp::ToneMode) == playingMode, "Bank import attached the current sound to a new tab or changed it");

    // A real alpha.3 session lacks both tone.mode and the editing-slot property.
    const auto xml = juce::AudioProcessor::getXmlFromBinary(bytes.getData(), static_cast<int>(bytes.getSize()));
    auto legacy = juce::ValueTree::fromXml(*xml);
    legacy.removeProperty("editingSlot", nullptr);
    for (auto snapshot : legacy)
        for (std::size_t i = amp::legacyParameterCount; i < amp::parameterCount; ++i)
            snapshot.removeChild(snapshot.getChildWithProperty("id", amp::parameterSpecs()[i].id), nullptr);
    juce::MemoryBlock legacyBytes;
    juce::AudioProcessor::copyXmlToBinary(*legacy.createXml(), legacyBytes);
    restored.setStateInformation(legacyBytes.getData(), static_cast<int>(legacyBytes.getSize()));
    check(restored.getEditingSlot() == -1 && get(restored, amp::ToneMode) == 1.f,
          "A legacy current sound did not default to detached Blend mode");
    for (int i = 0; i < 5; ++i) {
        restored.recallSlot(i);
        check(get(restored, amp::ToneMode) == 1.f, "A legacy saved slot did not default to Blend mode");
    }
}

void performanceControls() {
    AmpAudioProcessor processor;
    std::array<amp::Snapshot, 5> saved;
    for (int slot = 0; slot < 5; ++slot) {
        processor.recallFactoryPreset(slot + 5);
        set(processor, amp::Morph, .1f * static_cast<float>(slot + 1));
        set(processor, amp::OutputGain, .42f);
        set(processor, amp::EffectsBypass, 1.f);
        processor.moveStage(0, slot + 1);
        processor.storeSlot(slot);
        for (std::size_t i = 0; i < amp::parameterCount; ++i) saved[static_cast<std::size_t>(slot)].values[i] = get(processor, i);
        saved[static_cast<std::size_t>(slot)].order = processor.getStageOrder();
    }
    set(processor, amp::OutputGain, .73f);
    set(processor, amp::EffectsBypass, 0.f);
    const float output = get(processor, amp::OutputGain);

    struct PerformanceHost final : juce::AudioProcessorListener {
        std::array<int, amp::parameterCount> active {}, began {}, changed {}, ended {};
        bool onMessageThread = true, balanced = true, captureNext = false;
        juce::MemoryBlock duringRecall;
        void checkThread() {
            const auto* messages = juce::MessageManager::getInstanceWithoutCreating();
            onMessageThread = onMessageThread && messages != nullptr && messages->isThisTheMessageThread();
        }
        void audioProcessorParameterChanged(juce::AudioProcessor* p, int index, float) override {
            checkThread();
            const auto i = static_cast<std::size_t>(index);
            balanced = balanced && active[i] == 1;
            ++changed[i];
            if (captureNext) { captureNext = false; p->getStateInformation(duringRecall); }
        }
        void audioProcessorParameterChangeGestureBegin(juce::AudioProcessor*, int index) override {
            checkThread();
            const auto i = static_cast<std::size_t>(index);
            balanced = balanced && active[i] == 0;
            ++active[i]; ++began[i];
        }
        void audioProcessorParameterChangeGestureEnd(juce::AudioProcessor*, int index) override {
            checkThread();
            const auto i = static_cast<std::size_t>(index);
            balanced = balanced && active[i] == 1;
            --active[i]; ++ended[i];
        }
        void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails&) override { checkThread(); }
    } host;
    processor.addListener(&host);
    check(processor.getPerformanceCommandSerial() == 0, "Performance serial must start inactive");
    check(processor.applyPerformanceControl(0), "Clean performance command rejected on message thread");
    check(get(processor, amp::EffectsBypass) == 1.f, "Fist/zero command did not enable clean comparison");
    for (std::size_t i = 0; i < amp::parameterCount; ++i) {
        const int expected = i == amp::EffectsBypass ? 1 : 0;
        check(host.began[i] == expected && host.changed[i] == expected && host.ended[i] == expected,
              "Clean command changed parameters outside its one host gesture");
    }

    for (int command = 1; command <= 5; ++command) {
        host.captureNext = true;
        check(processor.applyPerformanceControl(command), "Valid slot performance command rejected");
        check(get(processor, amp::EffectsBypass) == 0.f, "Performance slot did not re-enable effects after clean comparison");
        check(get(processor, amp::OutputGain) == output, "Performance slot changed the current output gain");
        check(processor.getSelectedSlot() == command - 1, "Performance gesture mapped to the wrong slot");
        check(processor.getStageOrder() == saved[static_cast<std::size_t>(command - 1)].order, "Performance recall lost stage order");
        check(processor.getPerformanceCommandSerial() == static_cast<std::uint64_t>(command + 1), "Accepted command did not advance Store cancellation serial");
        AmpAudioProcessor captured;
        captured.setStateInformation(host.duringRecall.getData(), static_cast<int>(host.duringRecall.getSize()));
        for (std::size_t i = 0; i < amp::parameterCount; ++i) {
            const auto& spec = amp::parameterSpecs()[i];
            const float expected = i == amp::OutputGain ? output : i == amp::EffectsBypass ? 0.f : saved[static_cast<std::size_t>(command - 1)].values[i];
            const float tolerance = std::max(1e-5f, (spec.maximum - spec.minimum) * 1e-6f);
            check(std::abs(get(processor, i) - expected) < tolerance, "Performance recall lost a stored parameter");
            check(std::abs(get(captured, i) - get(processor, i)) < tolerance, "Host captured partial camera/keyboard recall state");
        }
        check(captured.getStageOrder() == processor.getStageOrder(), "Host captured partial performance routing");
    }
    check(host.onMessageThread && host.balanced, "Performance host notifications left the message thread or unbalanced gestures");
    for (std::size_t i = 0; i < amp::parameterCount; ++i) {
        const int expected = i == amp::EffectsBypass ? 6 : 5;
        check(host.began[i] == expected && host.changed[i] == expected && host.ended[i] == expected && host.active[i] == 0,
              "Performance recalls did not notify every host parameter exactly once");
    }

    juce::MemoryBlock before, after;
    processor.getStateInformation(before);
    check(!processor.applyPerformanceControl(-1) && !processor.applyPerformanceControl(6), "Invalid performance command accepted");
    bool workerAccepted = true;
    std::thread worker([&] { workerAccepted = processor.applyPerformanceControl(0); });
    worker.join();
    check(!workerAccepted, "Performance command dispatched host notifications from a worker thread");
    processor.getStateInformation(after);
    check(before == after && processor.getPerformanceCommandSerial() == 6, "Rejected performance command changed persistent state or serial");
    processor.removeListener(&host);

    const auto xml = juce::AudioProcessor::getXmlFromBinary(after.getData(), static_cast<int>(after.getSize()));
    check(xml != nullptr, "Performance state is not valid XML");
    const auto state = juce::ValueTree::fromXml(*xml);
    check(state.getNumProperties() == 5 && state.hasProperty("schema") && state.hasProperty("name") && state.hasProperty("bankName") && state.hasProperty("selectedSlot") && state.hasProperty("editingSlot"),
          "Transient camera/session state entered project properties");
    check(state.getNumChildren() == 7, "Transient camera/session state entered project children");
    for (const auto& child : state) {
        const bool slot = child.hasType("SLOT");
        check(slot || child.hasType("CURRENT") || child.hasType("NAMED"), "Unexpected camera/session state node");
        check(child.getNumProperties() == (slot ? 3 : 1) && child.hasProperty("order"), "Transient state entered a tone snapshot");
        check(child.getNumChildren() == static_cast<int>(amp::parameterCount), "Snapshot includes transient performance fields");
        for (const auto& parameter : child)
            check(parameter.hasType("P") && parameter.getNumProperties() == 2 && parameter.hasProperty("id") && parameter.hasProperty("value"),
                  "Snapshot parameter includes transient performance fields");
    }
    AmpAudioProcessor restored;
    restored.setStateInformation(after.getData(), static_cast<int>(after.getSize()));
    check(restored.getPerformanceCommandSerial() == 0, "Session restore revived transient performance commands");
}

void portablePresetFiles() {
    const auto& specs = amp::parameterSpecs();
    const auto snapshotOf = [](AmpAudioProcessor& processor) {
        amp::Snapshot snapshot;
        for (std::size_t i = 0; i < amp::parameterCount; ++i) snapshot.values[i] = get(processor, i);
        snapshot.order = processor.getStageOrder();
        return snapshot;
    };
    const auto sameValues = [&](const amp::Snapshot& actual, const amp::Snapshot& expected, bool includeLocal) {
        check(actual.order == expected.order, "Portable file lost stage order");
        for (std::size_t i = 0; i < amp::parameterCount; ++i) {
            if (!includeLocal && (i == amp::OutputGain || i == amp::EffectsBypass)) continue;
            const float tolerance = std::max(1e-5f, (specs[i].maximum - specs[i].minimum) * 1e-6f);
            check(std::abs(actual.values[i] - expected.values[i]) <= tolerance, "Portable file lost a parameter value");
        }
    };
    AmpAudioProcessor source, target;
    for (std::size_t i = 0; i < amp::parameterCount; ++i) {
        const auto fraction = static_cast<float>((i % 5) + 1) / 6.f;
        set(source, i, amp::sanitizeValue(i, specs[i].minimum + (specs[i].maximum - specs[i].minimum) * fraction));
    }
    for (int side = 0; side < 2; ++side) {
        set(source, amp::sideIndex(side, amp::PitchEnabled), 1.f);
        set(source, amp::sideIndex(side, amp::PitchSemitones), 7.f);
    }
    source.moveStage(0, 7);
    source.moveStage(3, 1);
    const auto original = snapshotOf(source);
    juce::String error, message;
    juce::MemoryBlock beforeExport, afterExport;
    source.getStateInformation(beforeExport);
    const auto sound = source.exportPresetFile("Portable sound", false, error);
    source.getStateInformation(afterExport);
    check(sound.isNotEmpty() && error.isEmpty() && beforeExport == afterExport, "Export failed or changed the current session");
    amp::presetfile::Document soundDocument;
    check(amp::presetfile::parse(sound, soundDocument).wasOk(), "Export did not produce a valid shared sound");
    check(!soundDocument.isBank && soundDocument.tones.size() == 1 && soundDocument.name == "Portable sound"
        && soundDocument.origin == amp::presetfile::nativeOrigin(source.isStudio()), "Export metadata is wrong");
    sameValues(soundDocument.tones.front().snapshot, original, false);
    const auto json = juce::JSON::parse(sound);
    const auto parameters = json["tones"][0]["parameters"];
    check(parameters.getDynamicObject() != nullptr && parameters.getDynamicObject()->getProperties().size() == 93,
          "Portable sound must contain exactly 93 musical parameters");
    check(!parameters.hasProperty("output.gain") && !parameters.hasProperty("effects.bypass"), "Local monitoring settings leaked into a portable file");
    std::array<juce::String, 5> originalSlotNames;
    for (int i = 0; i < 5; ++i) originalSlotNames[static_cast<std::size_t>(i)] = target.getSlotName(i);
    set(target, amp::OutputGain, .43f);
    set(target, amp::EffectsBypass, 1.f);
    auto expected = original;
    expected.values[amp::OutputGain] = get(target, amp::OutputGain);
    expected.values[amp::EffectsBypass] = get(target, amp::EffectsBypass);

    struct ImportHost final : juce::AudioProcessorListener {
        std::array<int, amp::parameterCount> active {}, began {}, changed {}, ended {};
        bool captured = false, balanced = true, messageThread = true;
        juce::MemoryBlock state;
        void checkThread() {
            const auto* messages = juce::MessageManager::getInstanceWithoutCreating();
            messageThread = messageThread && messages != nullptr && messages->isThisTheMessageThread();
        }
        void audioProcessorParameterChanged(juce::AudioProcessor* processor, int index, float) override {
            checkThread();
            const auto i = static_cast<std::size_t>(index);
            balanced = balanced && active[i] == 1;
            ++changed[i];
            if (!captured) { captured = true; processor->getStateInformation(state); }
        }
        void audioProcessorParameterChangeGestureBegin(juce::AudioProcessor*, int index) override {
            checkThread();
            const auto i = static_cast<std::size_t>(index);
            balanced = balanced && active[i] == 0;
            ++active[i]; ++began[i];
        }
        void audioProcessorParameterChangeGestureEnd(juce::AudioProcessor*, int index) override {
            checkThread();
            const auto i = static_cast<std::size_t>(index);
            balanced = balanced && active[i] == 1;
            --active[i]; ++ended[i];
        }
        void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails&) override { checkThread(); }
    } host;
    target.addListener(&host);
    check(target.importPresetFile(sound, false, message), "Valid sound import rejected");
    target.removeListener(&host);
    check(host.captured && host.messageThread && host.balanced, "Sound import broke synchronous host state capture or host gestures");
    for (std::size_t i = 0; i < amp::parameterCount; ++i)
        check(host.active[i] == 0 && host.began[i] == 1 && host.changed[i] == 1 && host.ended[i] == 1,
              "Sound import did not notify every host parameter exactly once");
    sameValues(snapshotOf(target), expected, true);
    check(target.getPresetName() == "Portable sound" && target.getSelectedSlot() == -1
        && target.getPerformanceCommandSerial() == 1, "Sound import did not name the current sound or cancel pending Store");
    for (int i = 0; i < 5; ++i)
        check(target.getSlotName(i) == originalSlotNames[static_cast<std::size_t>(i)], "Single sound import replaced a bank slot");
    AmpAudioProcessor captured;
    captured.setStateInformation(host.state.getData(), static_cast<int>(host.state.getSize()));
    sameValues(snapshotOf(captured), expected, true);

    std::vector<juce::String> rejected { "{", sound.substring(0, sound.length() / 2) };
    auto future = juce::JSON::parse(sound);
    future.getDynamicObject()->setProperty("version", 4);
    rejected.push_back(juce::JSON::toString(future));
    auto invalidNote = juce::JSON::parse(sound);
    invalidNote["tones"][0]["parameters"].getDynamicObject()->setProperty("b.correction.note.fs", .5);
    rejected.push_back(juce::JSON::toString(invalidNote));
    auto missing = juce::JSON::parse(sound);
    missing["tones"][0]["parameters"].getDynamicObject()->removeProperty("morph");
    rejected.push_back(juce::JSON::toString(missing));
    auto outside = juce::JSON::parse(sound);
    outside["tones"][0]["parameters"].getDynamicObject()->setProperty("morph", 1.5);
    rejected.push_back(juce::JSON::toString(outside));
    auto local = juce::JSON::parse(sound);
    local["tones"][0]["parameters"].getDynamicObject()->setProperty("output.gain", 1.0);
    rejected.push_back(juce::JSON::toString(local));
    juce::MemoryBlock beforeRejected, afterRejected;
    target.getStateInformation(beforeRejected);
    const auto serialBeforeRejected = target.getPerformanceCommandSerial();
    for (const auto& invalid : rejected)
        check(!target.importPresetFile(invalid, false, message) && message.isNotEmpty(), "Malformed sound file accepted");
    check(!target.importPresetFile(sound, true, message), "Single sound was accepted as a bank");
    check(!target.renameCurrentPreset(" ", message) && !target.renameCurrentPreset("\nPortable sound", message),
          "Blank or control-character names were accepted");
    check(target.exportPresetFile(juce::String::repeatedString("x", 41), false, error).isEmpty() && error.isNotEmpty(),
          "Overlong export name accepted");
    bool workerImport = true, workerRename = true;
    std::thread worker([&] {
        juce::String workerMessage;
        workerImport = target.importPresetFile(sound, false, workerMessage);
        workerRename = target.renameCurrentPreset("Worker rename", workerMessage);
    });
    worker.join();
    check(!workerImport && !workerRename, "Worker-thread file action dispatched host notifications");
    target.getStateInformation(afterRejected);
    check(beforeRejected == afterRejected && target.getPerformanceCommandSerial() == serialBeforeRejected,
          "Rejected file or rename changed parameters, bank, metadata, or Store serial");

    const auto boundarySpaces = juce::String::charToString(0x00a0) + juce::String::charToString(0xfeff);
    check(target.renameCurrentPreset(boundarySpaces + "  Named variation  " + boundarySpaces, message),
          "Valid Unicode-boundary current-sound rename rejected");
    check(target.getPresetName() == "Named variation" && target.getPerformanceCommandSerial() == serialBeforeRejected + 1,
          "Explicit rename did not trim NBSP/BOM consistently or failed to cancel pending Store");
    sameValues(snapshotOf(target), expected, true);
    for (int i = 0; i < 5; ++i)
        check(target.getSlotName(i) == originalSlotNames[static_cast<std::size_t>(i)], "Rename changed a slot without Store");

    std::array<amp::Snapshot, 5> bankSnapshots;
    for (int i = 0; i < 5; ++i) {
        source.recallFactoryPreset(i + 5);
        set(source, amp::Morph, .13f * static_cast<float>(i + 1));
        source.moveStage(0, i + 1);
        check(source.renameCurrentPreset("Portable slot " + juce::String(i + 1), message), "Bank source rename failed");
        source.storeSlot(i);
        bankSnapshots[static_cast<std::size_t>(i)] = snapshotOf(source);
    }
    // Host automation does not overwrite a tab. Explicit editor routing does.
    set(source, amp::Morph, .99f);
    source.moveStage(0, 7);
    bankSnapshots.back().order = source.getStageOrder();
    const auto bank = source.exportPresetFile("Travel bank", true, error);
    amp::presetfile::Document bankDocument;
    check(bank.isNotEmpty() && amp::presetfile::parse(bank, bankDocument).wasOk()
        && bankDocument.isBank && bankDocument.tones.size() == 5, "Five-slot bank export failed");
    for (int i = 0; i < 5; ++i) {
        check(bankDocument.tones[static_cast<std::size_t>(i)].name == "Portable slot " + juce::String(i + 1), "Bank export lost a slot name");
        sameValues(bankDocument.tones[static_cast<std::size_t>(i)].snapshot, bankSnapshots[static_cast<std::size_t>(i)], false);
    }
    check(!target.importPresetFile(bank, false, message), "Bank was accepted as a single sound");
    const auto playing = snapshotOf(target);
    const auto playingName = target.getPresetName();
    struct BankHost final : juce::AudioProcessorListener {
        int parameterChanges = 0, displayChanges = 0;
        juce::MemoryBlock state;
        void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override { ++parameterChanges; }
        void audioProcessorChanged(juce::AudioProcessor* processor, const ChangeDetails&) override {
            ++displayChanges;
            processor->getStateInformation(state);
        }
    } bankHost;
    target.addListener(&bankHost);
    const auto serialBeforeBank = target.getPerformanceCommandSerial();
    check(target.importPresetFile(bank, true, message), "Valid bank import rejected");
    target.removeListener(&bankHost);
    sameValues(snapshotOf(target), playing, true);
    check(target.getPresetName() == playingName && target.getBankName() == "Travel bank" && target.getSelectedSlot() == -1,
          "Bank import changed the current sound or failed to update bank metadata");
    check(target.getPerformanceCommandSerial() == serialBeforeBank + 1 && bankHost.parameterChanges == 0
        && bankHost.displayChanges > 0 && bankHost.state.getSize() > 0, "Bank replacement changed audio parameters or failed host state reentry");
    AmpAudioProcessor restoredBank;
    restoredBank.setStateInformation(bankHost.state.getData(), static_cast<int>(bankHost.state.getSize()));
    sameValues(snapshotOf(restoredBank), playing, true);
    check(restoredBank.getBankName() == "Travel bank", "Bank name was not saved in the DAW session");
    auto invalidBank = juce::JSON::parse(bank);
    invalidBank["tones"][4]["parameters"].getDynamicObject()->removeProperty("morph");
    juce::MemoryBlock beforeInvalidBank, afterInvalidBank;
    target.getStateInformation(beforeInvalidBank);
    const auto serialBeforeInvalidBank = target.getPerformanceCommandSerial();
    check(!target.importPresetFile(juce::JSON::toString(invalidBank), true, message), "Bank with an invalid final slot was accepted");
    target.getStateInformation(afterInvalidBank);
    check(beforeInvalidBank == afterInvalidBank && target.getPerformanceCommandSerial() == serialBeforeInvalidBank,
          "Rejected bank partially replaced slots, names, current sound or Store serial");
    for (int i = 0; i < 5; ++i) {
        check(target.getSlotName(i) == "Portable slot " + juce::String(i + 1)
            && restoredBank.getSlotName(i) == target.getSlotName(i), "Bank import or session restore published incomplete slot names");
        target.recallSlot(i);
        restoredBank.recallSlot(i);
        auto recalled = bankSnapshots[static_cast<std::size_t>(i)];
        recalled.values[amp::OutputGain] = playing.values[amp::OutputGain];
        recalled.values[amp::EffectsBypass] = playing.values[amp::EffectsBypass];
        sameValues(snapshotOf(target), recalled, true);
        sameValues(snapshotOf(restoredBank), recalled, true);
    }

    // An alpha.2 session has no bank name; optional alpha.3 metadata remains backward compatible.
    const auto legacyXml = juce::AudioProcessor::getXmlFromBinary(beforeExport.getData(), static_cast<int>(beforeExport.getSize()));
    check(legacyXml != nullptr, "Cannot make legacy session fixture");
    auto legacyState = juce::ValueTree::fromXml(*legacyXml);
    legacyState.removeProperty("bankName", nullptr);
    juce::MemoryBlock legacyBytes;
    juce::AudioProcessor::copyXmlToBinary(*legacyState.createXml(), legacyBytes);
    restoredBank.setStateInformation(legacyBytes.getData(), static_cast<int>(legacyBytes.getSize()));
    check(restoredBank.getBankName() == "Performance bank", "Legacy session failed to restore its default bank name");

    target.prepareToPlay(48000.0, 64);
    const auto report = target.getDiagnosticReport();
    check(report.contains("Version: 0.1.0-alpha.8") && report.contains("Sample rate: 48000 Hz")
        && report.contains("Maximum block: 64 samples") && report.contains("Host: ") && report.contains(target.getName()),
          "Diagnostic report omitted useful version, host or audio data");
    check(!report.contains("Portable slot") && !report.contains("Travel bank") && !report.contains("http://")
        && !report.contains("https://") && !report.contains("token"), "Diagnostic report exposed sound contents or companion session data");
    target.releaseResources();
}

std::vector<float> renderDelayImpulse(bool sync, float manualSeconds, juce::AudioPlayHead* playhead, int& latency) {
    AmpAudioProcessor processor;
    processor.setPlayHead(playhead);
    auto values = amp::defaultValues();
    values[amp::GateEnabled] = values[amp::CompressorEnabled] = values[amp::EffectsBypass] = 0.f;
    values[amp::Morph] = 0.f;
    values[amp::OutputGain] = 1.f;
    for (int side = 0; side < 2; ++side) {
        values[amp::sideIndex(side, amp::Drive)] = values[amp::sideIndex(side, amp::ReverbMix)] = 0.f;
        values[amp::sideIndex(side, amp::SynthEnabled)] = values[amp::sideIndex(side, amp::PitchEnabled)] = 0.f;
        values[amp::sideIndex(side, amp::ToneCutoff)] = 12000.f;
        values[amp::sideIndex(side, amp::DelayMix)] = .5f;
        values[amp::sideIndex(side, amp::DelayFeedback)] = 0.f;
        values[amp::sideIndex(side, amp::DelayTime)] = manualSeconds;
        values[amp::sideIndex(side, amp::DelayDivision)] = 3.f; // Quarter note.
        values[amp::sideIndex(side, amp::DelaySync)] = sync ? 1.f : 0.f;
    }
    for (std::size_t i = 0; i < values.size(); ++i) set(processor, i, values[i]);
    processor.setRateAndBufferSizeDetails(48000, 64);
    processor.prepareToPlay(48000, 64);
    latency = processor.getLatencySamples();
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> empty(2, 0);
    processor.processBlock(empty, midi); // A zero-length callback is not the first audio block.
    std::vector<float> output(48000, 0.f);
    for (int frame = 0; frame < static_cast<int>(output.size()); frame += 64) {
        const int count = std::min(64, static_cast<int>(output.size()) - frame);
        juce::AudioBuffer<float> audio(2, count);
        audio.clear();
        if (frame == 0) { audio.setSample(0, 0, .5f); audio.setSample(1, 0, .5f); }
        processor.processBlock(audio, midi);
        for (int i = 0; i < count; ++i) output[static_cast<std::size_t>(frame + i)] = audio.getSample(0, i);
    }
    processor.releaseResources();
    return output;
}

void delayTempoFallback() {
    int latency = 0, comparisonLatency = 0;
    const auto syncedWithoutTempo = renderDelayImpulse(true, .04f, nullptr, latency);
    const auto manual = renderDelayImpulse(false, .04f, nullptr, comparisonLatency);
    check(latency == comparisonLatency, "Delay sync changed host latency");
    for (std::size_t i = 0; i < manual.size(); ++i)
        check(std::abs(syncedWithoutTempo[i] - manual[i]) < 1e-6f, "Missing host tempo did not use manual delay from the first sample");
    float echoPeak = 0.f;
    for (int i = latency + 1915; i < latency + 1985; ++i)
        echoPeak = std::max(echoPeak, std::abs(syncedWithoutTempo[static_cast<std::size_t>(i)]));
    check(echoPeak > .01f, "Manual 40 ms fallback echo is missing");

    struct KnownTempo final : juce::AudioPlayHead {
        juce::Optional<PositionInfo> getPosition() const override {
            PositionInfo position;
            position.setBpm(120.0);
            return position;
        }
    } host;
    const auto syncedWithTempo = renderDelayImpulse(true, .04f, &host, latency);
    const auto halfSecond = renderDelayImpulse(false, .5f, nullptr, comparisonLatency);
    float difference = 0.f;
    for (std::size_t i = 0; i < halfSecond.size(); ++i)
        difference = std::max(difference, std::abs(syncedWithTempo[i] - halfSecond[i]));
    const auto echoPeakAt = [latency](const std::vector<float>& audio) {
        int peak = latency + 23000;
        for (int i = peak + 1; i < latency + 25000; ++i)
            if (std::abs(audio[static_cast<std::size_t>(i)]) > std::abs(audio[static_cast<std::size_t>(peak)])) peak = i;
        return peak;
    };
    // The skewed float manual-time parameter round trip can turn 0.5 seconds
    // into 0.50000006 (about 0.003 samples). Allow that interpolation difference,
    // but require the first echo peak at the same sample, with no startup glide.
    check(difference < 1e-4f && std::abs(echoPeakAt(syncedWithTempo) - echoPeakAt(halfSecond)) <= 1,
          "Known host tempo did not initialize the first echo at its beat division");
}

void pitchTelemetry() {
    AmpAudioProcessor processor, reference;
    auto values = amp::defaultValues();
    values[amp::GateEnabled] = values[amp::CompressorEnabled] = values[amp::EffectsBypass] = 0.f;
    values[amp::OutputGain] = 1.f;
    values[amp::ToneMode] = static_cast<float>(amp::ToneModeValue::Blend);
    for (int side = 0; side < 2; ++side) {
        values[amp::sideIndex(side, amp::Drive)] = values[amp::sideIndex(side, amp::DelayMix)]
            = values[amp::sideIndex(side, amp::ReverbMix)] = 0.f;
        values[amp::sideIndex(side, amp::SynthEnabled)] = values[amp::sideIndex(side, amp::PitchEnabled)] = 0.f;
        values[amp::sideIndex(side, amp::ToneCutoff)] = 12000.f;
        values[amp::sideIndex(side, amp::PitchMix)] = 1.f;
    }
    for (std::size_t i = 0; i < values.size(); ++i) { set(processor, i, values[i]); set(reference, i, values[i]); }
    processor.storeSlot(0);
    processor.setRateAndBufferSizeDetails(48000, 128);
    reference.setRateAndBufferSizeDetails(48000, 128);
    processor.prepareToPlay(48000, 128);
    reference.prepareToPlay(48000, 128);
    const auto latency = processor.getLatencySamples();
    const auto empty = [](amp::PitchReading reading) {
        return reading.frequency == 0.f && reading.confidence == 0.f && reading.targetNote == -1;
    };
    const auto hasInput = [&](int side) {
        const auto reading = processor.getPitchReading(side);
        return std::abs(reading.frequency - 437.5f) < 2.f && reading.confidence > .9f && reading.confidence <= 1.f;
    };
    check(empty(processor.getPitchReading(-1)) && empty(processor.getPitchReading(2))
          && empty(processor.getPitchReading(0)), "Pitch telemetry must start empty and reject invalid sides");
    processor.setPitchMonitorEnabled(-1, true);
    processor.setPitchMonitorEnabled(2, true);

    juce::MemoryBlock stateBefore, stateAfter;
    processor.getStateInformation(stateBefore);
    juce::String error;
    const auto soundBefore = processor.exportPresetFile("Telemetry sound", false, error);
    const auto bankBefore = processor.exportPresetFile("Telemetry bank", true, error);
    check(error.isEmpty() && soundBefore.isNotEmpty() && bankBefore.isNotEmpty(), "Could not capture telemetry persistence baseline");
    const auto snapshotRevision = processor.getSnapshotRevision();
    const auto performanceRevision = processor.getPerformanceCommandSerial();
    struct TelemetryHost final : juce::AudioProcessorListener {
        int changes = 0, gestures = 0, metadata = 0;
        void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override { ++changes; }
        void audioProcessorParameterChangeGestureBegin(juce::AudioProcessor*, int) override { ++gestures; }
        void audioProcessorParameterChangeGestureEnd(juce::AudioProcessor*, int) override { ++gestures; }
        void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails&) override { ++metadata; }
    } host;
    processor.addListener(&host);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> audio(2, 128), comparison(2, 128);
    int frame = 0;
    bool compareAudio = true;
    const auto render = [&](int blocks, bool silent = false, bool bypassed = false) {
        for (int block = 0; block < blocks; ++block) {
            for (int sample = 0; sample < audio.getNumSamples(); ++sample) {
                const auto input = silent ? 0.f : static_cast<float>(.2 * std::sin(6.283185307179586 * 437.5 * (frame + sample) / 48000));
                for (int ch = 0; ch < 2; ++ch) { audio.setSample(ch, sample, input); comparison.setSample(ch, sample, input); }
            }
            if (bypassed) processor.processBlockBypassed(audio, midi);
            else processor.processBlock(audio, midi);
            if (compareAudio) {
                reference.processBlock(comparison, midi);
                for (int ch = 0; ch < 2; ++ch) for (int sample = 0; sample < audio.getNumSamples(); ++sample)
                    check(audio.getSample(ch, sample) == comparison.getSample(ch, sample), "Enabling pitch telemetry changed rendered audio");
            }
            frame += audio.getNumSamples();
        }
        check(processor.getLatencySamples() == latency, "Pitch telemetry changed host latency");
    };
    render(96);
    check(empty(processor.getPitchReading(0)) && empty(processor.getPitchReading(1)), "Hidden correction monitors published readings");
    const auto serialBefore = processor.getPitchReadingSerial();
    processor.setPitchMonitorEnabled(0, true);
    render(96);
    if (processor.isStudio()) {
        check(hasInput(0) && processor.getPitchReading(0).targetNote == -1, "Disabled correction must still monitor a qualified input when requested");
        check(processor.getTrackedFrequency(0) == 0.f, "Correction input telemetry incorrectly depends on the disabled synth tracker");
    } else check(empty(processor.getPitchReading(0)), "Live unexpectedly enabled the Studio pitch monitor");
    check(empty(processor.getPitchReading(1)), "Enabling the A monitor also enabled B");
    processor.setPitchMonitorEnabled(1, true);
    render(96);
    check(!processor.isStudio() || (hasInput(0) && hasInput(1)), "Both requested correction monitors did not acquire the input");
    check(processor.getPitchReadingSerial() > serialBefore, "Audio publishing did not advance the telemetry serial");
    processor.getStateInformation(stateAfter);
    check(stateBefore == stateAfter && soundBefore == processor.exportPresetFile("Telemetry sound", false, error)
          && bankBefore == processor.exportPresetFile("Telemetry bank", true, error),
          "Pitch readings or monitor flags changed a session, sound or saved bank");
    check(host.changes == 0 && host.gestures == 0 && host.metadata == 0 && processor.getSelectedSlot() == 0
          && processor.getSnapshotRevision() == snapshotRevision && processor.getPerformanceCommandSerial() == performanceRevision,
          "Pitch telemetry edited a preset or notified the host as automation");
    processor.removeListener(&host);
    AmpAudioProcessor restored;
    restored.setStateInformation(stateAfter.getData(), static_cast<int>(stateAfter.getSize()));
    check(empty(restored.getPitchReading(0)) && empty(restored.getPitchReading(1)), "Session restore revived transient pitch readings");

    processor.setPitchMonitorEnabled(0, false);
    check(empty(processor.getPitchReading(0)), "Disabling a monitor left its cached reading visible");
    render(64);
    check(!processor.isStudio() || hasInput(1), "Disabling A stopped the independent B input monitor");
    processor.setPitchMonitorEnabled(0, true);
    render(64);
    compareAudio = false;

    if (processor.isStudio()) {
        for (int side = 0; side < 2; ++side) {
            set(processor, amp::correctionIndex(side, amp::CorrectionEnabled), 1.f);
            for (int note = 0; note < 12; ++note)
                set(processor, amp::correctionNoteIndex(side, note), note == (side == 0 ? 0 : 4) ? 1.f : 0.f);
        }
        render(96);
        check(hasInput(0) && hasInput(1) && processor.getPitchReading(0).targetNote == 72 && processor.getPitchReading(1).targetNote == 64,
              "Coherent A/B telemetry lost the input frequency or each side's allowed MIDI target");
        set(processor, amp::correctionNoteIndex(0, 4), 1.f);
        set(processor, amp::correctionNoteIndex(0, 0), 0.f);
        check(processor.getPitchReading(0).targetNote == -1, "Excluded targets remained visible while audio callbacks were paused");
        set(processor, amp::correctionNoteIndex(0, 4), 0.f);
        set(processor, amp::sideIndex(0, amp::PitchEnabled), 1.f);
        set(processor, amp::sideIndex(0, amp::PitchSemitones), 12.f);
        render(96);
        check(hasInput(0) && processor.getPitchReading(0).targetNote == -1 && processor.getPitchReading(1).targetNote == 64,
              "All notes off hid the input, fabricated a target, or changed the other side's reading");
        set(processor, amp::correctionNoteIndex(0, 0), 1.f);
        render(96);
        check(hasInput(0) && processor.getPitchReading(0).targetNote == 84,
              "Input telemetry was transposed or target telemetry ignored manual octave transposition");
        for (const auto parameter : { amp::correctionIndex(0, amp::CorrectionEnabled), amp::sideIndex(0, amp::PitchMix),
                                     amp::correctionIndex(0, amp::CorrectionAmount), static_cast<std::size_t>(amp::EffectsBypass) }) {
            const auto enabledValue = get(processor, parameter);
            set(processor, parameter, parameter == amp::EffectsBypass ? 1.f : 0.f);
            check(processor.getPitchReading(0).targetNote == -1, "Turning correction off left a cached target visible");
            render(64);
            check(hasInput(0) && processor.getPitchReading(0).targetNote == -1,
                  "Correction bypass conditions hid the requested input or published an inaudible target");
            set(processor, parameter, enabledValue);
        }
        render(64);

        // The monitored input belongs to the Pitch stage, so an earlier echo
        // can remain pitched after the host's dry input has become silent.
        for (int side = 0; side < 2; ++side) {
            set(processor, amp::sideIndex(side, amp::DelayMix), .8f);
            set(processor, amp::sideIndex(side, amp::DelayFeedback), .7f);
            set(processor, amp::sideIndex(side, amp::DelayTime), .08f);
            set(processor, amp::sideIndex(side, amp::DelaySync), 0.f);
        }
        processor.moveStage(6, 3); // Delay before Pitch.
        render(160);
        render(96, true);
        check(hasInput(0) && hasInput(1), "Raw host silence hid qualified echo tails entering the Pitch stage");
        for (int side = 0; side < 2; ++side) set(processor, amp::sideIndex(side, amp::DelayMix), 0.f);
        processor.moveStage(3, 6);
        render(96);
    }

    const auto beforeBypass = processor.getPitchReadingSerial();
    render(1, false, true);
    check(empty(processor.getPitchReading(0)) && empty(processor.getPitchReading(1))
          && processor.getPitchReadingSerial() > beforeBypass, "Host bypass retained stale pitch telemetry");
    render(96);
    check(!processor.isStudio() || hasInput(0), "Pitch monitor failed to recover after host bypass");
    render(96, true);
    check(empty(processor.getPitchReading(0)) && empty(processor.getPitchReading(1)), "Silent Pitch-stage input retained the previous note beyond detector release");
    render(96);
    juce::AudioBuffer<float> noInput(0, 128);
    processor.processBlock(noInput, midi);
    check(empty(processor.getPitchReading(0)) && empty(processor.getPitchReading(1)), "A callback without input retained pitch telemetry");
    render(96);
    juce::AudioBuffer<float> noSamples(2, 0);
    processor.processBlock(noSamples, midi);
    check(empty(processor.getPitchReading(0)) && empty(processor.getPitchReading(1)), "An empty callback retained pitch telemetry");
    render(96);
    processor.reset();
    check(empty(processor.getPitchReading(0)) && empty(processor.getPitchReading(1)), "Host reset retained pitch telemetry");
    render(96);
    check(!processor.isStudio() || hasInput(0), "Host reset lost the requested monitor flags");
    processor.prepareToPlay(48000, 128);
    check(empty(processor.getPitchReading(0)) && empty(processor.getPitchReading(1)), "Reprepare retained pitch telemetry");
    render(96);
    processor.releaseResources();
    check(empty(processor.getPitchReading(0)) && empty(processor.getPitchReading(1)), "Release retained pitch telemetry");
    render(1);
    check(empty(processor.getPitchReading(0)) && empty(processor.getPitchReading(1)), "Unprepared processing revived pitch telemetry");
    reference.releaseResources();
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
        correctionStateAndSlots(); std::cout << "PASS: correction defaults, independent A/B keyboards and tabs, automation isolation, session restore and legacy migration\n";
        editablePresetTabs(); std::cout << "PASS: isolated editable tabs, Single/Blend persistence, automation isolation and legacy migration\n";
        performanceControls(); std::cout << "PASS: camera/keyboard performance commands, host notifications and transient-state isolation\n";
        portablePresetFiles(); std::cout << "PASS: portable sounds and banks, 93 values/routes, monitoring isolation, host reentry, rollback and session restore\n";
        audioContract(); std::cout << "PASS: changing host blocks, rates, automation, fixed latency and aligned unity bypass\n";
        pitchTelemetry(); std::cout << "PASS: transient input/target pitch readings, independent monitor flags, unchanged audio/state/automation, lifecycle and bypass clearing\n";
        delayTempoFallback(); std::cout << "PASS: manual delay fallback and known host tempo from the first audio sample\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n'; return 1;
    }
}
