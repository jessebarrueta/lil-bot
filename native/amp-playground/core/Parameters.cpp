// Native parameter contract mirrors the browser schema at 4b3ce419. IDs are stable.
#include "Parameters.h"
#include <algorithm>
#include <cmath>

namespace amp {
namespace {
const std::array<ParameterSpec, parameterCount> specs {{
    { "morph", "Morph", "", 0.0f, 1.0f, 0.25f, ParameterKind::Continuous, false },
    { "output.gain", "Output", "", 0.0f, 1.0f, 0.6f, ParameterKind::Continuous, false },
    { "effects.bypass", "Clean comparison", "", 0.0f, 1.0f, 0.0f, ParameterKind::Boolean, false },
    { "a.drive", "A Drive", "", 0.0f, 1.0f, 0.24f, ParameterKind::Continuous, false },
    { "a.tone.cutoff", "A Tone", "Hz", 200.0f, 12000.0f, 3900.0f, ParameterKind::Continuous, true },
    { "a.delay.mix", "A Delay mix", "", 0.0f, 0.8f, 0.08f, ParameterKind::Continuous, false },
    { "a.delay.feedback", "A Feedback", "", 0.0f, 0.8f, 0.19f, ParameterKind::Continuous, false },
    { "a.delay.time", "A Delay time", "s", 0.04f, 1.5f, 0.31f, ParameterKind::Continuous, true },
    { "a.delay.sync", "A Sync delay", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "a.delay.division", "A Delay division", "", 0.0f, 5.0f, 2.0f, ParameterKind::Choice, false },
    { "a.reverb.mix", "A Reverb mix", "", 0.0f, 0.8f, 0.15f, ParameterKind::Continuous, false },
    { "a.pitch.enabled", "A Pitch enabled", "", 0.0f, 1.0f, 0.0f, ParameterKind::Boolean, false },
    { "a.pitch.semitones", "A Pitch shift", "st", -24.0f, 12.0f, -12.0f, ParameterKind::Integer, false },
    { "a.pitch.cents", "A Fine tune", "ct", -100.0f, 100.0f, 0.0f, ParameterKind::Continuous, false },
    { "a.pitch.mix", "A Pitch mix", "", 0.0f, 1.0f, 1.0f, ParameterKind::Continuous, false },
    { "a.synth.enabled", "A Synth enabled", "", 0.0f, 1.0f, 0.0f, ParameterKind::Boolean, false },
    { "a.synth.mix", "A Guitar / synth", "", 0.0f, 1.0f, 0.65f, ParameterKind::Continuous, false },
    { "a.synth.wave", "A Osc 1 wave", "", 0.0f, 3.0f, 0.0f, ParameterKind::Choice, false },
    { "a.synth.octave", "A Osc 1 octave", "", -1.0f, 1.0f, 0.0f, ParameterKind::Integer, false },
    { "a.synth.wave2", "A Osc 2 wave", "", 0.0f, 3.0f, 3.0f, ParameterKind::Choice, false },
    { "a.synth.octave2", "A Osc 2 octave", "", -1.0f, 1.0f, 0.0f, ParameterKind::Integer, false },
    { "a.synth.detune", "A Osc 2 detune", "ct", -25.0f, 25.0f, 0.0f, ParameterKind::Continuous, false },
    { "a.synth.oscMix", "A Oscillator balance", "", 0.0f, 1.0f, 0.35f, ParameterKind::Continuous, false },
    { "a.synth.cutoff", "A Synth cutoff", "Hz", 120.0f, 8000.0f, 2600.0f, ParameterKind::Continuous, true },
    { "a.synth.resonance", "A Resonance", "Q", 0.5f, 6.0f, 0.8f, ParameterKind::Continuous, true },
    { "a.synth.attack", "A Synth attack", "s", 0.002f, 0.4f, 0.01f, ParameterKind::Continuous, true },
    { "a.synth.release", "A Synth release", "s", 0.02f, 1.2f, 0.16f, ParameterKind::Continuous, true },
    { "a.synth.glide", "A Glide", "s", 0.0f, 0.2f, 0.035f, ParameterKind::Continuous, false },
    { "b.drive", "B Drive", "", 0.0f, 1.0f, 0.08f, ParameterKind::Continuous, false },
    { "b.tone.cutoff", "B Tone", "Hz", 200.0f, 12000.0f, 6700.0f, ParameterKind::Continuous, true },
    { "b.delay.mix", "B Delay mix", "", 0.0f, 0.8f, 0.39f, ParameterKind::Continuous, false },
    { "b.delay.feedback", "B Feedback", "", 0.0f, 0.8f, 0.47f, ParameterKind::Continuous, false },
    { "b.delay.time", "B Delay time", "s", 0.04f, 1.5f, 0.31f, ParameterKind::Continuous, true },
    { "b.delay.sync", "B Sync delay", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "b.delay.division", "B Delay division", "", 0.0f, 5.0f, 2.0f, ParameterKind::Choice, false },
    { "b.reverb.mix", "B Reverb mix", "", 0.0f, 0.8f, 0.4f, ParameterKind::Continuous, false },
    { "b.pitch.enabled", "B Pitch enabled", "", 0.0f, 1.0f, 0.0f, ParameterKind::Boolean, false },
    { "b.pitch.semitones", "B Pitch shift", "st", -24.0f, 12.0f, -12.0f, ParameterKind::Integer, false },
    { "b.pitch.cents", "B Fine tune", "ct", -100.0f, 100.0f, 0.0f, ParameterKind::Continuous, false },
    { "b.pitch.mix", "B Pitch mix", "", 0.0f, 1.0f, 1.0f, ParameterKind::Continuous, false },
    { "b.synth.enabled", "B Synth enabled", "", 0.0f, 1.0f, 0.0f, ParameterKind::Boolean, false },
    { "b.synth.mix", "B Guitar / synth", "", 0.0f, 1.0f, 0.65f, ParameterKind::Continuous, false },
    { "b.synth.wave", "B Osc 1 wave", "", 0.0f, 3.0f, 0.0f, ParameterKind::Choice, false },
    { "b.synth.octave", "B Osc 1 octave", "", -1.0f, 1.0f, 0.0f, ParameterKind::Integer, false },
    { "b.synth.wave2", "B Osc 2 wave", "", 0.0f, 3.0f, 3.0f, ParameterKind::Choice, false },
    { "b.synth.octave2", "B Osc 2 octave", "", -1.0f, 1.0f, 0.0f, ParameterKind::Integer, false },
    { "b.synth.detune", "B Osc 2 detune", "ct", -25.0f, 25.0f, 0.0f, ParameterKind::Continuous, false },
    { "b.synth.oscMix", "B Oscillator balance", "", 0.0f, 1.0f, 0.35f, ParameterKind::Continuous, false },
    { "b.synth.cutoff", "B Synth cutoff", "Hz", 120.0f, 8000.0f, 2600.0f, ParameterKind::Continuous, true },
    { "b.synth.resonance", "B Resonance", "Q", 0.5f, 6.0f, 0.8f, ParameterKind::Continuous, true },
    { "b.synth.attack", "B Synth attack", "s", 0.002f, 0.4f, 0.01f, ParameterKind::Continuous, true },
    { "b.synth.release", "B Synth release", "s", 0.02f, 1.2f, 0.16f, ParameterKind::Continuous, true },
    { "b.synth.glide", "B Glide", "s", 0.0f, 0.2f, 0.035f, ParameterKind::Continuous, false },
    { "gate.enabled", "Gate enabled", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "gate.threshold", "Gate threshold", "dB", -90.0f, -15.0f, -55.0f, ParameterKind::Continuous, false },
    { "gate.attack", "Gate attack", "s", 0.001f, 0.05f, 0.003f, ParameterKind::Continuous, true },
    { "gate.hold", "Gate hold", "s", 0.0f, 0.5f, 0.08f, ParameterKind::Continuous, false },
    { "gate.release", "Gate release", "s", 0.02f, 1.0f, 0.12f, ParameterKind::Continuous, true },
    { "compressor.enabled", "Compressor enabled", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "compressor.threshold", "Compressor threshold", "dB", -60.0f, 0.0f, -24.0f, ParameterKind::Continuous, false },
    { "compressor.ratio", "Compressor ratio", ":1", 1.0f, 20.0f, 3.0f, ParameterKind::Continuous, true },
    { "compressor.attack", "Compressor attack", "s", 0.001f, 0.1f, 0.01f, ParameterKind::Continuous, true },
    { "compressor.release", "Compressor release", "s", 0.03f, 1.0f, 0.15f, ParameterKind::Continuous, true },
    { "compressor.makeup", "Makeup gain", "dB", -12.0f, 18.0f, 0.0f, ParameterKind::Continuous, false },
    { "tone.mode", "Single / Blend", "", 0.0f, 1.0f, 1.0f, ParameterKind::Choice, false },
    { "a.correction.enabled", "A Pitch correction", "", 0.0f, 1.0f, 0.0f, ParameterKind::Boolean, false },
    { "a.correction.amount", "A Correction amount", "", 0.0f, 1.0f, 1.0f, ParameterKind::Continuous, false },
    { "a.correction.speed", "A Retune speed", "s", 0.005f, 0.3f, 0.05f, ParameterKind::Continuous, true },
    { "a.correction.note.c", "A Allow C", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "a.correction.note.cs", "A Allow C#", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "a.correction.note.d", "A Allow D", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "a.correction.note.ds", "A Allow D#", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "a.correction.note.e", "A Allow E", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "a.correction.note.f", "A Allow F", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "a.correction.note.fs", "A Allow F#", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "a.correction.note.g", "A Allow G", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "a.correction.note.gs", "A Allow G#", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "a.correction.note.a", "A Allow A", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "a.correction.note.as", "A Allow A#", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "a.correction.note.b", "A Allow B", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "b.correction.enabled", "B Pitch correction", "", 0.0f, 1.0f, 0.0f, ParameterKind::Boolean, false },
    { "b.correction.amount", "B Correction amount", "", 0.0f, 1.0f, 1.0f, ParameterKind::Continuous, false },
    { "b.correction.speed", "B Retune speed", "s", 0.005f, 0.3f, 0.05f, ParameterKind::Continuous, true },
    { "b.correction.note.c", "B Allow C", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "b.correction.note.cs", "B Allow C#", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "b.correction.note.d", "B Allow D", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "b.correction.note.ds", "B Allow D#", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "b.correction.note.e", "B Allow E", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "b.correction.note.f", "B Allow F", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "b.correction.note.fs", "B Allow F#", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "b.correction.note.g", "B Allow G", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "b.correction.note.gs", "B Allow G#", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "b.correction.note.a", "B Allow A", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "b.correction.note.as", "B Allow A#", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false },
    { "b.correction.note.b", "B Allow B", "", 0.0f, 1.0f, 1.0f, ParameterKind::Boolean, false }
}};
}
const std::array<ParameterSpec, parameterCount>& parameterSpecs() noexcept { return specs; }
Values defaultValues() noexcept { Values result {}; for (std::size_t i=0;i<parameterCount;++i) result[i]=specs[i].defaultValue; return result; }
float sanitizeValue(std::size_t i, float value) noexcept {
    if(i>=parameterCount) return 0.f;
    const auto& s=specs[i]; if(!std::isfinite(value)) return s.defaultValue;
    value=std::clamp(value,s.minimum,s.maximum);
    return s.kind==ParameterKind::Continuous ? value : std::round(value);
}
bool validOrder(const Order& order) noexcept {
    unsigned seen=0; for(auto stage:order) { unsigned s=static_cast<unsigned>(stage); if(s>=8 || (seen & (1u<<s))) return false; seen|=1u<<s; } return seen==255u;
}
std::uint32_t encodeOrder(const Order& candidate) noexcept {
    const auto& order=validOrder(candidate)?candidate:defaultOrder;
    std::uint32_t value=0; for(unsigned i=0;i<8;++i) value|=static_cast<std::uint32_t>(order[i])<<(3*i); return value;
}
Order decodeOrder(std::uint32_t bits) noexcept {
    Order order{}; for(unsigned i=0;i<8;++i) order[i]=static_cast<Stage>((bits>>(3*i))&7u); return validOrder(order)?order:defaultOrder;
}
const char* stageName(Stage stage) noexcept {
    constexpr const char* names[]={"Gate","Compressor","Guitar synth","Pitch / octave","Drive / fuzz","Tone filter","Delay","Reverb"};
    const auto i=static_cast<unsigned>(stage); return i<8?names[i]:"Unknown";
}
const std::array<FactoryPreset,14>& factoryPresets() noexcept {
    static const std::array<FactoryPreset,14> result = [] {
        std::array<FactoryPreset,14> presets {{
        {"Warm room", {{0.0f, 0.6f, 0.0f, 0.24f, 3900.0f, 0.08f, 0.19f, 0.31f, 1.0f, 2.0f, 0.15f, 0.0f, -12.0f, 0.0f, 1.0f, 0.0f, 0.65f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 2600.0f, 0.8f, 0.01f, 0.16f, 0.035f, 0.0f, 8800.0f, 0.0f, 0.0f, 0.31f, 1.0f, 2.0f, 0.06f, 0.0f, -12.0f, 0.0f, 1.0f, 0.0f, 0.65f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 2600.0f, 0.8f, 0.01f, 0.16f, 0.035f, 1.0f, -55.0f, 0.003f, 0.08f, 0.12f, 1.0f, -24.0f, 3.0f, 0.01f, 0.15f, 0.0f, 1.0f}, defaultOrder}},
        {"Velvet fuzz", {{0.0f, 0.6f, 0.0f, 0.86f, 2700.0f, 0.07f, 0.16f, 0.31f, 1.0f, 2.0f, 0.1f, 0.0f, -12.0f, 0.0f, 1.0f, 0.0f, 0.65f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 2600.0f, 0.8f, 0.01f, 0.16f, 0.035f, 0.24f, 3900.0f, 0.08f, 0.19f, 0.31f, 1.0f, 2.0f, 0.15f, 0.0f, -12.0f, 0.0f, 1.0f, 0.0f, 0.65f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 2600.0f, 0.8f, 0.01f, 0.16f, 0.035f, 1.0f, -55.0f, 0.003f, 0.08f, 0.12f, 1.0f, -24.0f, 3.0f, 0.01f, 0.15f, 0.0f, 1.0f}, defaultOrder}},
        {"Orbit", {{0.0f, 0.6f, 0.0f, 0.08f, 6700.0f, 0.39f, 0.47f, 0.31f, 1.0f, 2.0f, 0.4f, 0.0f, -12.0f, 0.0f, 1.0f, 0.0f, 0.65f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 2600.0f, 0.8f, 0.01f, 0.16f, 0.035f, 0.0f, 8800.0f, 0.0f, 0.0f, 0.31f, 1.0f, 2.0f, 0.06f, 0.0f, -12.0f, 0.0f, 1.0f, 0.0f, 0.65f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 2600.0f, 0.8f, 0.01f, 0.16f, 0.035f, 1.0f, -55.0f, 0.003f, 0.08f, 0.12f, 1.0f, -24.0f, 3.0f, 0.01f, 0.15f, 0.0f, 1.0f}, defaultOrder}},
        {"Fuzz in space", {{0.6f, 0.6f, 0.0f, 0.86f, 2700.0f, 0.07f, 0.16f, 0.31f, 1.0f, 2.0f, 0.1f, 0.0f, -12.0f, 0.0f, 1.0f, 0.0f, 0.65f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 2600.0f, 0.8f, 0.01f, 0.16f, 0.035f, 0.08f, 6700.0f, 0.39f, 0.47f, 0.31f, 1.0f, 2.0f, 0.4f, 0.0f, -12.0f, 0.0f, 1.0f, 0.0f, 0.65f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 2600.0f, 0.8f, 0.01f, 0.16f, 0.035f, 1.0f, -55.0f, 0.003f, 0.08f, 0.12f, 1.0f, -24.0f, 3.0f, 0.01f, 0.15f, 0.0f, 1.0f}, defaultOrder}},
        {"Glass house", {{0.15f, 0.6f, 0.0f, 0.0f, 8800.0f, 0.0f, 0.0f, 0.31f, 1.0f, 2.0f, 0.06f, 0.0f, -12.0f, 0.0f, 1.0f, 0.0f, 0.65f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 2600.0f, 0.8f, 0.01f, 0.16f, 0.035f, 0.08f, 6700.0f, 0.39f, 0.47f, 0.31f, 1.0f, 2.0f, 0.4f, 0.0f, -12.0f, 0.0f, 1.0f, 0.0f, 0.65f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 2600.0f, 0.8f, 0.01f, 0.16f, 0.035f, 1.0f, -55.0f, 0.003f, 0.08f, 0.12f, 1.0f, -24.0f, 3.0f, 0.01f, 0.15f, 0.0f, 1.0f}, defaultOrder}},
        {"Warm orbit", {{0.5f, 0.6f, 0.0f, 0.24f, 3900.0f, 0.08f, 0.19f, 0.31f, 1.0f, 2.0f, 0.15f, 0.0f, -12.0f, 0.0f, 1.0f, 0.0f, 0.65f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 2600.0f, 0.8f, 0.01f, 0.16f, 0.035f, 0.08f, 6700.0f, 0.39f, 0.47f, 0.31f, 1.0f, 2.0f, 0.4f, 0.0f, -12.0f, 0.0f, 1.0f, 0.0f, 0.65f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 2600.0f, 0.8f, 0.01f, 0.16f, 0.035f, 1.0f, -55.0f, 0.003f, 0.08f, 0.12f, 1.0f, -24.0f, 3.0f, 0.01f, 0.15f, 0.0f, 1.0f}, defaultOrder}},
        {"Soft focus", {{0.35f, 0.6f, 0.0f, 0.0f, 8800.0f, 0.0f, 0.0f, 0.31f, 1.0f, 2.0f, 0.06f, 0.0f, -12.0f, 0.0f, 1.0f, 0.0f, 0.65f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 2600.0f, 0.8f, 0.01f, 0.16f, 0.035f, 0.24f, 3900.0f, 0.08f, 0.19f, 0.31f, 1.0f, 2.0f, 0.15f, 0.0f, -12.0f, 0.0f, 1.0f, 0.0f, 0.65f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 2600.0f, 0.8f, 0.01f, 0.16f, 0.035f, 1.0f, -55.0f, 0.003f, 0.08f, 0.12f, 1.0f, -24.0f, 3.0f, 0.01f, 0.15f, 0.0f, 1.0f}, defaultOrder}},
        {"Distant sparks", {{0.75f, 0.6f, 0.0f, 0.0f, 8800.0f, 0.0f, 0.0f, 0.31f, 1.0f, 2.0f, 0.06f, 0.0f, -12.0f, 0.0f, 1.0f, 0.0f, 0.65f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 2600.0f, 0.8f, 0.01f, 0.16f, 0.035f, 0.08f, 6700.0f, 0.39f, 0.47f, 0.31f, 1.0f, 2.0f, 0.4f, 0.0f, -12.0f, 0.0f, 1.0f, 0.0f, 0.65f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 2600.0f, 0.8f, 0.01f, 0.16f, 0.035f, 1.0f, -55.0f, 0.003f, 0.08f, 0.12f, 1.0f, -24.0f, 3.0f, 0.01f, 0.15f, 0.0f, 1.0f}, defaultOrder}},
        {"Octave down", {{0.0f, 0.6f, 0.0f, 0.06f, 6400.0f, 0.05f, 0.14f, 0.31f, 1.0f, 2.0f, 0.08f, 1.0f, -12.0f, 0.0f, 1.0f, 0.0f, 0.65f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 2600.0f, 0.8f, 0.01f, 0.16f, 0.035f, 0.0f, 8800.0f, 0.0f, 0.0f, 0.31f, 1.0f, 2.0f, 0.06f, 0.0f, -12.0f, 0.0f, 1.0f, 0.0f, 0.65f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 2600.0f, 0.8f, 0.01f, 0.16f, 0.035f, 1.0f, -55.0f, 0.003f, 0.08f, 0.12f, 1.0f, -24.0f, 3.0f, 0.01f, 0.15f, 0.0f, 1.0f}, defaultOrder}},
        {"Pocket lead", {{0.0f, 0.6f, 0.0f, 0.07f, 7200.0f, 0.18f, 0.28f, 0.31f, 1.0f, 2.0f, 0.13f, 0.0f, -12.0f, 0.0f, 1.0f, 1.0f, 0.85f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 3200.0f, 1.4f, 0.008f, 0.18f, 0.025f, 0.0f, 8800.0f, 0.0f, 0.0f, 0.31f, 1.0f, 2.0f, 0.06f, 0.0f, -12.0f, 0.0f, 1.0f, 0.0f, 0.65f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 2600.0f, 0.8f, 0.01f, 0.16f, 0.035f, 1.0f, -55.0f, 0.003f, 0.08f, 0.12f, 1.0f, -24.0f, 3.0f, 0.01f, 0.15f, 0.0f, 1.0f}, defaultOrder}},
        {"Sub circuit", {{0.0f, 0.6f, 0.0f, 0.12f, 3100.0f, 0.0f, 0.0f, 0.31f, 1.0f, 2.0f, 0.04f, 0.0f, -12.0f, 0.0f, 1.0f, 1.0f, 1.0f, 2.0f, -1.0f, 3.0f, -1.0f, 0.0f, 0.35f, 950.0f, 1.0f, 0.006f, 0.14f, 0.04f, 0.24f, 3900.0f, 0.08f, 0.19f, 0.31f, 1.0f, 2.0f, 0.15f, 0.0f, -12.0f, 0.0f, 1.0f, 0.0f, 0.65f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 2600.0f, 0.8f, 0.01f, 0.16f, 0.035f, 1.0f, -55.0f, 0.003f, 0.08f, 0.12f, 1.0f, -24.0f, 3.0f, 0.01f, 0.15f, 0.0f, 1.0f}, defaultOrder}},
        {"Soft current", {{0.0f, 0.6f, 0.0f, 0.0f, 6600.0f, 0.25f, 0.36f, 0.31f, 1.0f, 2.0f, 0.38f, 0.0f, -12.0f, 0.0f, 1.0f, 1.0f, 0.8f, 0.0f, 0.0f, 0.0f, 0.0f, 7.0f, 0.5f, 2400.0f, 0.7f, 0.16f, 0.55f, 0.08f, 0.0f, 8800.0f, 0.0f, 0.0f, 0.31f, 1.0f, 2.0f, 0.06f, 0.0f, -12.0f, 0.0f, 1.0f, 0.0f, 0.65f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 2600.0f, 0.8f, 0.01f, 0.16f, 0.035f, 1.0f, -55.0f, 0.003f, 0.08f, 0.12f, 1.0f, -24.0f, 3.0f, 0.01f, 0.15f, 0.0f, 1.0f}, defaultOrder}},
        {"Guitar to synth", {{0.55f, 0.6f, 0.0f, 0.0f, 8800.0f, 0.0f, 0.0f, 0.31f, 1.0f, 2.0f, 0.06f, 0.0f, -12.0f, 0.0f, 1.0f, 0.0f, 0.65f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 2600.0f, 0.8f, 0.01f, 0.16f, 0.035f, 0.07f, 7200.0f, 0.18f, 0.28f, 0.31f, 1.0f, 2.0f, 0.13f, 0.0f, -12.0f, 0.0f, 1.0f, 1.0f, 0.85f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.35f, 3200.0f, 1.4f, 0.008f, 0.18f, 0.025f, 1.0f, -55.0f, 0.003f, 0.08f, 0.12f, 1.0f, -24.0f, 3.0f, 0.01f, 0.15f, 0.0f, 1.0f}, defaultOrder}},
        {"Deep current", {{0.18f, 0.6f, 0.0f, 0.18f, 3100.0f, 0.08f, 0.0f, 0.31f, 1.0f, 2.0f, 0.12f, 0.0f, -12.0f, 0.0f, 1.0f, 1.0f, 0.82f, 2.0f, 0.0f, 3.0f, -1.0f, 0.0f, 0.58f, 1400.0f, 1.2f, 0.005f, 0.19f, 0.025f, 0.0f, 6600.0f, 0.25f, 0.36f, 0.31f, 1.0f, 2.0f, 0.38f, 0.0f, -12.0f, 0.0f, 1.0f, 1.0f, 0.8f, 0.0f, 0.0f, 0.0f, 0.0f, 7.0f, 0.5f, 2400.0f, 0.7f, 0.16f, 0.55f, 0.08f, 1.0f, -55.0f, 0.003f, 0.08f, 0.12f, 1.0f, -24.0f, 3.0f, 0.01f, 0.15f, 0.0f, 1.0f}, defaultOrder}}
        }};
        const auto defaults = defaultValues();
        for (auto& preset : presets)
            for (std::size_t i = preCorrectionParameterCount; i < parameterCount; ++i)
                preset.snapshot.values[i] = defaults[i];
        return presets;
    }();
    return result;
}
} // namespace amp
