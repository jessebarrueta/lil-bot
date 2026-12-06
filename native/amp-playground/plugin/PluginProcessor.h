#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "AmpEngine.h"
#include <array>
#include <atomic>
#include <memory>
#include <mutex>

class CameraCompanion;

class AmpAudioProcessor final : public juce::AudioProcessor {
public:
    AmpAudioProcessor();
    ~AmpAudioProcessor() override;
    void prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override;
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 120.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;
    bool isStudio() const noexcept;

    juce::AudioProcessorValueTreeState parameters;
    void recallFactoryPreset(int index);
    // Editor-origin operations patch the active tab without capturing unrelated
    // DAW automation. Raw parameter changes alone never rewrite stored slots.
    void chooseFactoryForEditingSlot(int index);
    void recordEditorParameterEdit(std::size_t index, float physicalValue);
    int getEditingSlot() const noexcept { return editingSlot.load(std::memory_order_acquire); }
    void storeSlot(int index);
    void recallSlot(int index);
    // Message-thread performance commands: 0 = clean on, 1..5 = enable and recall a slot.
    // Invalid commands and calls from other threads leave the sound unchanged.
    bool applyPerformanceControl(int command);
    std::uint64_t getPerformanceCommandSerial() const noexcept { return performanceCommandSerial.load(std::memory_order_acquire); }
    // Complete sound/state publication revision. Odd while a snapshot is being applied.
    std::uint64_t getSnapshotRevision() const noexcept { return commandSerial.load(std::memory_order_acquire); }
    CameraCompanion& cameraCompanion() noexcept;
    juce::String getSlotName(int index) const;
    amp::Order getStageOrder() const noexcept;
    void moveStage(int from, int to);
    // Commit a drag only while its captured sound and route are still current.
    bool tryMoveStage(int from, int to, std::uint64_t expectedRevision, const amp::Order& expectedOrder);
    juce::String getPresetName() const;
    // Portable files exclude local output level and Clean comparison.
    // Import/rename are message-thread operations; export is read-only.
    bool importPresetFile(const juce::String& json, bool expectBank, juce::String& message);
    juce::String exportPresetFile(const juce::String& name, bool bank, juce::String& error) const;
    bool renameCurrentPreset(const juce::String& name, juce::String& message);
    juce::String getBankName() const;
    juce::String getDiagnosticReport() const;
    float getInputPeak() const noexcept { return inputPeak.load(); }
    float getOutputPeak() const noexcept { return outputPeak.load(); }
    float getTrackedFrequency(int side) const noexcept;
    // Transient Correction-page telemetry. These methods are safe for the
    // editor; only process() touches the core detector. Never saved/automated.
    void setPitchMonitorEnabled(int side, bool enabled) noexcept;
    amp::PitchReading getPitchReading(int side) const noexcept;
    std::uint64_t getPitchReadingSerial() const noexcept { return pitchReadingSerial.load(std::memory_order_acquire); }
    int getSelectedSlot() const;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout makeParameterLayout();
    amp::Snapshot readSnapshot() const noexcept;
    void publishSnapshot(const amp::Snapshot&, const juce::String& name, int slot, bool replaceSlot = false);
    bool moveStageImpl(int from, int to, std::uint64_t expectedRevision, const amp::Order* expectedOrder);
    void process(juce::AudioBuffer<float>&, bool hostBypassed);
    void clearPitchReadings() noexcept;
    struct Slot { amp::Snapshot snapshot; juce::String name; };
    std::array<std::atomic<float>*, amp::parameterCount> rawParameters {};
    std::array<Slot, 5> slots;
    mutable std::mutex stateMutex; // Editor/state operations only; never acquired in process().
    std::mutex publicationMutex; // Serializes control writers, not host state readers.
    amp::Snapshot namedSnapshot;
    amp::Snapshot recallSnapshot; // Coherent state while a complete recall updates host parameters.
    juce::String presetName { "Warm room / Orbit" };
    juce::String bankName { "Performance bank" };
    std::atomic<std::uint32_t> orderBits { amp::encodeOrder(amp::defaultOrder) };
    std::atomic<std::uint64_t> commandSerial { 0 };
    std::uint64_t lastCommandSerial = 0;
    amp::Snapshot appliedSnapshot;
    amp::Engine engine;
    double currentRate = 48000.0;
    std::atomic<double> diagnosticRate { 0.0 };
    std::atomic<int> diagnosticBlock { 0 };
    bool prepared = false;
    std::atomic<float> inputPeak { 0 }, outputPeak { 0 };
    std::array<std::atomic<float>, 2> trackedFrequency {{ 0.f, 0.f }};
    std::array<std::atomic<bool>, 2> pitchMonitorEnabled {{ false, false }};
    std::array<std::atomic<std::uint64_t>, 2> pitchReadings {{ 0, 0 }};
    std::atomic<std::uint64_t> pitchReadingSerial { 0 };
    std::atomic<int> selectedSlot { -1 };
    std::atomic<int> editingSlot { -1 };
    std::array<std::vector<float>, 2> hostBypassDelay;
    int bypassWritePosition = 0;
    float hostBypassMix = 0.f;
    std::atomic<std::uint64_t> performanceCommandSerial { 0 }; // Transient UI cancellation signal; never saved.
    std::unique_ptr<CameraCompanion> companion; // Destroy first, before any callback targets.
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AmpAudioProcessor)
};
