#include "VocalParameters.h"
#include <algorithm>
#include <cmath>

namespace vocal {
const std::array<Spec, Count>& specs() noexcept {
    using K = amp::ParameterKind;
    static const std::array<Spec, Count> list {{
        {"tune.enabled", "Pitch correction", "", 0, 1, 1, K::Boolean},
        {"tune.amount", "Tune intensity", "%", 0, 100, 16.25f, K::Continuous},
        {"tune.retune", "Retune speed", "ms", 5, 300, 90, K::Continuous, true},
        {"synth.mix", "Voice / synth", "%", 0, 100, 0, K::Continuous},
        {"synth.character", "Synth character", "", 0, 3, 0, K::Choice},
        {"synth.brightness", "Synth brightness", "%", 0, 100, 45, K::Continuous},
        {"synth.octave", "Synth octave", "", -1, 1, 0, K::Integer},
        {"output.db", "Output", "dB", -24, 6, 0, K::Continuous},
        {"tune.root", "Song key", "", 0, 11, 0, K::Choice},
        {"tune.scale", "Scale", "", 0, 5, 0, K::Choice},
        {"compare", "Hear original", "", 0, 1, 0, K::Boolean},
        {"note.c", "Allow C", "", 0, 1, 1, K::Boolean},
        {"note.cs", "Allow C sharp", "", 0, 1, 1, K::Boolean},
        {"note.d", "Allow D", "", 0, 1, 1, K::Boolean},
        {"note.ds", "Allow D sharp", "", 0, 1, 1, K::Boolean},
        {"note.e", "Allow E", "", 0, 1, 1, K::Boolean},
        {"note.f", "Allow F", "", 0, 1, 1, K::Boolean},
        {"note.fs", "Allow F sharp", "", 0, 1, 1, K::Boolean},
        {"note.g", "Allow G", "", 0, 1, 1, K::Boolean},
        {"note.gs", "Allow G sharp", "", 0, 1, 1, K::Boolean},
        {"note.a", "Allow A", "", 0, 1, 1, K::Boolean},
        {"note.as", "Allow A sharp", "", 0, 1, 1, K::Boolean},
        {"note.b", "Allow B", "", 0, 1, 1, K::Boolean},
        {"synth.hold", "Note hold", "ms", 0, 1000, 80, K::Continuous},
        {"synth.release", "Synth release", "ms", 20, 1200, 160, K::Continuous},
        {"robot.source", "Layer", "", 0, 2, 0, K::Choice},
        {"robot.clarity", "Consonants", "%", 0, 100, 55, K::Continuous},
        {"anchor.mode", "Pitch target", "", 0, 2, 0, K::Choice},
        {"anchor.window", "Opening window", "ms", 40, 300, 100, K::Continuous}
    }};
    return list;
}
const std::array<Preset, 5>& presets() noexcept {
    static const std::array<Preset, 5> list {{
        {"Soft focus", "Gentle correction. Your voice stays in front.", {1, 16.25f, 90, 0, 0, 45, 0, 80, 160}},
        {"Hard line", "Hard note lock for deliberate, stepped tuning.", {1, 100, 5, 0, 1, 65, 0, 80, 160}},
        {"Velvet circuit", "A soft synth tucked under your tuned voice.", {1, 50, 65, 28, 0, 35, 0, 120, 240}},
        {"Neon lead", "Hard tuning and a sustained, voice-driven synth.", {1, 100, 5, 72, 1, 75, 0, 100, 180}},
        {"Low orbit", "A rounded synth one octave below your voice.", {1, 65, 40, 48, 3, 38, -1, 180, 320}}
    }};
    return list;
}
float sanitize(std::size_t i, float value) noexcept {
    if (i >= Count) return 0;
    const auto& spec = specs()[i];
    if (!std::isfinite(value)) value = spec.initial;
    value = std::clamp(value, spec.min, spec.max);
    return spec.kind == amp::ParameterKind::Continuous ? value : std::round(value);
}
Values defaults() noexcept {
    Values values {};
    for (std::size_t i = 0; i < Count; ++i) values[i] = specs()[i].initial;
    return values;
}
unsigned noteMask(const Values& v) noexcept {
    const int scale = static_cast<int>(sanitize(Scale, v[Scale]));
    if (scale == 0) return 4095;
    if (scale == 5) {
        unsigned mask = 0;
        for (int n = 0; n < 12; ++n) if (sanitize(NoteC + n, v[NoteC + n]) > .5f) mask |= 1u << n;
        return mask;
    }
    constexpr unsigned masks[] {4095, 0xAB5, 0x5AD, 0x295, 0x4A9};
    const int root = static_cast<int>(sanitize(Root, v[Root]));
    const unsigned mask = masks[scale];
    return ((mask << root) | (mask >> (12 - root))) & 4095u;
}
amp::Values engineValues(const Values& source) noexcept {
    auto v = defaults();
    for (std::size_t i = 0; i < Count; ++i) v[i] = sanitize(i, source[i]);
    auto result = amp::defaultValues();
    result[amp::correctionIndex(0, amp::CorrectionEnabled)] = v[TuneEnabled];
    result[amp::correctionIndex(0, amp::CorrectionAmount)] = std::min(1.f, v[Amount] / 25.f);
    result[amp::correctionIndex(0, amp::CorrectionSpeed)] = v[Retune] * .001f;
    const auto mask = noteMask(v);
    for (int n = 0; n < 12; ++n) result[amp::correctionNoteIndex(0, n)] = (mask & (1u << n)) != 0 ? 1.f : 0.f;
    constexpr int first[] {2, 0, 3, 3}, second[] {3, 1, 2, 2};
    constexpr float detune[] {4, 6, 9, 0}, balance[] {.35f, .3f, .25f, .2f};
    const auto character = static_cast<int>(v[Character]);
    result[amp::sideIndex(0, amp::SynthWave)] = static_cast<float>(first[character]);
    result[amp::sideIndex(0, amp::SynthWave2)] = static_cast<float>(second[character]);
    result[amp::sideIndex(0, amp::SynthOctave)] = v[Octave];
    result[amp::sideIndex(0, amp::SynthOctave2)] = v[Octave];
    result[amp::sideIndex(0, amp::SynthDetune)] = detune[character];
    result[amp::sideIndex(0, amp::SynthOscMix)] = balance[character];
    result[amp::sideIndex(0, amp::SynthCutoff)] = 300.f * std::pow(8000.f / 300.f, v[Brightness] * .01f);
    result[amp::sideIndex(0, amp::SynthResonance)] = .7f;
    result[amp::sideIndex(0, amp::SynthAttack)] = .008f;
    result[amp::sideIndex(0, amp::SynthRelease)] = v[SynthRelease] * .001f;
    result[amp::sideIndex(0, amp::SynthGlide)] = .005f;
    return result;
}
float tuningHardness(const Values& v) noexcept { return std::max(0.f, (sanitize(Amount, v[Amount]) - 25.f) / 75.f); }
int matchingPreset(const Values& v) noexcept {
    for (std::size_t p = 0; p < presets().size(); ++p) {
        bool match = true;
        for (std::size_t i = 0; i < soundParameters.size(); ++i) if (std::abs(v[soundParameters[i]] - presets()[p].sound[i]) > .001f) match = false;
        if (match) return static_cast<int>(p);
    }
    return -1;
}
} // namespace vocal
