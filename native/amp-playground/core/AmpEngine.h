#pragma once
#include "Parameters.h"
#include <memory>

namespace amp {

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
    void process(float* const* channels, int numChannels, int numSamples, double bpm = 120.0) noexcept;
    int latencySamples() const noexcept;
    float trackingFrequency(int side) const noexcept;
    float trackingConfidence(int side) const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace amp
