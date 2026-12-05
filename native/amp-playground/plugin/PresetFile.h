#pragma once
#include <juce_core/juce_core.h>
#include "Parameters.h"
#include <vector>

// Portable sounds exclude monitoring levels, Clean, audio and device state.
namespace amp::presetfile {
constexpr std::size_t maxFileBytes = 128 * 1024;
constexpr int version = 1;
struct Tone {
    juce::String name;
    amp::Snapshot snapshot { amp::defaultValues(), amp::defaultOrder };
};
struct Document {
    bool isBank = false;
    juce::String name;
    juce::String origin;
    std::vector<Tone> tones;
};
// Deterministic Unicode whitespace trimming, shared with browser name rules.
juce::String trimName(const juce::String& text);
// Output arguments are unchanged on failure.
juce::Result parse(const juce::String& text, Document& output);
juce::Result write(const Document& document, juce::String& output);
juce::String compatibilityNote(const Document&, amp::Mode target);
const char* nativeOrigin(bool studio) noexcept;
}
