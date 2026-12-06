#pragma once
#include "Parameters.h"
#include <memory>

namespace amp {

// A qualified observation of the audio entering the Studio Pitch stage.
// targetNote is the allowed MIDI destination, or -1 when no correction applies.
struct PitchReading {
    float frequency = 0.f;
    float confidence = 0.f;
    int targetNote = -1;
};

// Owns all allocation. prepare/reset are called while the host has stopped rendering.
// The process/control methods below are bounded and do not allocate or lock.
class Engine {
public:
    Engine();
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;
    void prepare(double sampleRate, int maximumBlockSize, Mode mode);
    void reset() noexcept;
    void setParameters(const Values& values) noexcept;
    void setOrder(const Order& order) noexcept;
    void applySnapshot(const Snapshot& snapshot) noexcept;
    void process(float* const* channels, int numChannels, int numSamples, double bpm = 0.0) noexcept;
    int latencySamples() const noexcept;
    float trackingFrequency(int side) const noexcept;
    float trackingConfidence(int side) const noexcept;
    // Audio-thread controls/observations; the wrapper publishes copies to the UI.
    // Monitoring is Studio-only, independent of saved sounds and audio processing.
    void setPitchMonitorEnabled(int side, bool enabled) noexcept;
    PitchReading pitchReading(int side) const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace amp
