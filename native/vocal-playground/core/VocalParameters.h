#pragma once
#include "AmpEngine.h"
#include <array>

namespace vocal {
enum Parameter : std::size_t {
    TuneEnabled, Amount, Retune, SynthMix, Character, Brightness, Octave,
    OutputDb, Root, Scale, Compare, NoteC, SynthHold = NoteC + 12, SynthRelease, Source, Clarity, Anchor, Window, Count
};
using Values = std::array<float, Count>;
struct Spec {
    const char* id;
    const char* name;
    const char* unit;
    float min, max, initial;
    amp::ParameterKind kind;
    bool logarithmic = false;
};
struct Preset {
    const char* name;
    const char* description;
    std::array<float, 9> sound; // Tone only: keep song key, custom notes and output.
};
constexpr std::array<Parameter, 9> soundParameters {TuneEnabled, Amount, Retune, SynthMix, Character, Brightness, Octave, SynthHold, SynthRelease};
const std::array<Spec, Count>& specs() noexcept;
const std::array<Preset, 5>& presets() noexcept;
Values defaults() noexcept;
float sanitize(std::size_t, float) noexcept;
unsigned noteMask(const Values&) noexcept;
amp::Values engineValues(const Values&) noexcept;
float tuningHardness(const Values&) noexcept;
int matchingPreset(const Values&) noexcept;
constexpr const char* noteNames[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
} // namespace vocal
