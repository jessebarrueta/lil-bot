#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace amp {

constexpr std::size_t legacyParameterCount = 64;
constexpr std::size_t parameterCount = 65;
constexpr std::size_t sideParameterCount = 25;
using Values = std::array<float, parameterCount>;

// New controls are appended so released automation indices remain unchanged.
enum GlobalParameter : std::size_t { Morph = 0, OutputGain = 1, EffectsBypass = 2, ToneMode = 64 };
enum class ToneModeValue { Single = 0, Blend = 1 };
enum SideParameter : std::size_t {
    Drive, ToneCutoff, DelayMix, DelayFeedback, DelayTime, DelaySync, DelayDivision,
    ReverbMix, PitchEnabled, PitchSemitones, PitchCents, PitchMix,
    SynthEnabled, SynthMix, SynthWave, SynthOctave, SynthWave2, SynthOctave2,
    SynthDetune, SynthOscMix, SynthCutoff, SynthResonance, SynthAttack, SynthRelease, SynthGlide
};
constexpr std::size_t sideIndex(int side, SideParameter p) noexcept {
    return 3 + static_cast<std::size_t>(side) * sideParameterCount + static_cast<std::size_t>(p);
}
enum DynamicsParameter : std::size_t {
    GateEnabled = 53, GateThreshold, GateAttack, GateHold, GateRelease,
    CompressorEnabled, CompressorThreshold, CompressorRatio, CompressorAttack,
    CompressorRelease, CompressorMakeup
};
enum class Stage : std::uint8_t { Gate, Compressor, Synth, Pitch, Drive, Filter, Delay, Reverb };
using Order = std::array<Stage, 8>;
constexpr Order defaultOrder {{ Stage::Gate, Stage::Compressor, Stage::Synth, Stage::Pitch,
    Stage::Drive, Stage::Filter, Stage::Delay, Stage::Reverb }};
constexpr std::array<float, 6> delayDivisions {{ 0.25f, 0.5f, 0.75f, 1.f, 1.5f, 2.f }};
enum class Mode { Live, Studio };
enum class ParameterKind { Continuous, Integer, Boolean, Choice };

struct ParameterSpec {
    const char* id;
    const char* name;
    const char* unit;
    float minimum, maximum, defaultValue;
    ParameterKind kind;
    bool logarithmic;
};
struct Snapshot {
    Values values {};
    Order order = defaultOrder;
};
struct FactoryPreset {
    const char* name;
    Snapshot snapshot;
};

const std::array<ParameterSpec, parameterCount>& parameterSpecs() noexcept;
Values defaultValues() noexcept;
float sanitizeValue(std::size_t index, float value) noexcept;
bool validOrder(const Order& order) noexcept;
std::uint32_t encodeOrder(const Order& order) noexcept;
Order decodeOrder(std::uint32_t bits) noexcept;
const char* stageName(Stage stage) noexcept;
const std::array<FactoryPreset, 14>& factoryPresets() noexcept;

} // namespace amp
