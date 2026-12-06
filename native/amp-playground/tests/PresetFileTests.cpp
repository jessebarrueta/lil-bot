#include "PresetFile.h"
#include <cmath>
#include <functional>
#include <iostream>
#include <stdexcept>

namespace {
using namespace amp::presetfile;
void check(bool passed, const char* message) { if (!passed) throw std::runtime_error(message); }
Document fixture(bool bank) {
    Document result;
    result.name = bank ? "Native performance bank" : juce::String::fromUTF8(u8"\u00c1mbar \U0001f3b8");
    result.origin = "native-studio";
    result.isBank = bank;
    for (int slot = 0; slot < (bank ? 5 : 1); ++slot) {
        Tone tone;
        tone.name = bank ? "Native sound " + juce::String(slot + 1) : result.name;
        const auto& specs = amp::parameterSpecs();
        for (std::size_t i = 0; i < specs.size(); ++i) {
            const auto& spec = specs[i];
            const float fraction = static_cast<float>((i * 7 + static_cast<std::size_t>(slot) * 13) % 101) / 100.f;
            tone.snapshot.values[i] = amp::sanitizeValue(i, spec.minimum + (spec.maximum - spec.minimum) * fraction);
        }
        tone.snapshot.values[amp::sideIndex(0, amp::PitchCents)] = 12.375f;
        tone.snapshot.values[amp::sideIndex(1, amp::PitchCents)] = -8.625f;
        tone.snapshot.values[amp::sideIndex(0, amp::PitchEnabled)] = 1.f;
        tone.snapshot.values[amp::ToneMode] = slot % 2 == 0 ? 0.f : 1.f;
        for (std::size_t i = 0; i < 8; ++i) tone.snapshot.order[i] = static_cast<amp::Stage>((i + static_cast<std::size_t>(slot) + 3) % 8);
        result.tones.push_back(tone);
    }
    return result;
}
juce::String encode(const Document& document) {
    juce::String result;
    const auto status = write(document, result);
    if (status.failed()) throw std::runtime_error(status.getErrorMessage().toStdString());
    return result;
}
void same(const Document& a, const Document& b) {
    check(a.isBank == b.isBank && a.name == b.name && a.origin == b.origin && a.tones.size() == b.tones.size(), "Portable metadata did not roundtrip");
    for (std::size_t slot = 0; slot < a.tones.size(); ++slot) {
        check(a.tones[slot].name == b.tones[slot].name && a.tones[slot].snapshot.order == b.tones[slot].snapshot.order, "Sound name or route lost on roundtrip");
        for (std::size_t i = 0; i < amp::parameterCount; ++i) {
            if (i == amp::OutputGain || i == amp::EffectsBypass) continue;
            check(a.tones[slot].snapshot.values[i] == b.tones[slot].snapshot.values[i], "Portable value changed on roundtrip");
        }
        check(b.tones[slot].snapshot.values[amp::OutputGain] == amp::defaultValues()[amp::OutputGain]
              && b.tones[slot].snapshot.values[amp::EffectsBypass] == amp::defaultValues()[amp::EffectsBypass], "Local monitoring values entered the file");
    }
}
void rejects(const juce::String& text) {
    const auto before = fixture(false);
    auto after = before;
    check(parse(text, after).failed(), "Malformed sound file was accepted");
    check(before.name == after.name && before.origin == after.origin && before.isBank == after.isBank
          && before.tones.size() == after.tones.size(), "Failed parse changed output metadata");
    for (std::size_t i = 0; i < before.tones.size(); ++i)
        check(before.tones[i].name == after.tones[i].name && before.tones[i].snapshot.values == after.tones[i].snapshot.values
              && before.tones[i].snapshot.order == after.tones[i].snapshot.order, "Failed parse changed output sound");
}
void malformed() {
    const auto good = encode(fixture(false));
    const auto root = juce::JSON::parse(good);
    auto mutated = [&](const std::function<void(juce::var&)>& change) {
        auto copy = root.clone(); change(copy); rejects(juce::JSON::toString(copy));
    };
    mutated([](auto& v) { v.getDynamicObject()->setProperty("version", 4); });
    mutated([](auto& v) { v.getDynamicObject()->setProperty("version", 1); }); // v1 must not contain new mode or correction keys
    mutated([](auto& v) { v.getDynamicObject()->setProperty("version", 2); }); // v2 must not silently drop correction keys
    mutated([](auto& v) { v.getDynamicObject()->setProperty("version", true); });
    mutated([](auto& v) { v.getDynamicObject()->setProperty("origin", "unknown"); });
    mutated([](auto& v) { v.getDynamicObject()->setProperty("kind", "bank"); });
    mutated([](auto& v) { v.getDynamicObject()->setProperty("camera", "private"); });
    mutated([](auto& v) { v.getDynamicObject()->setProperty("name", " "); });
    mutated([](auto& v) { v.getDynamicObject()->setProperty("name", "Bad\nname"); });
    mutated([](auto& v) { v.getDynamicObject()->setProperty("name", juce::String::repeatedString("a", 41)); });
    mutated([](auto& v) { v["tones"][0]["parameters"].getDynamicObject()->removeProperty("a.drive"); });
    mutated([](auto& v) { v["tones"][0]["parameters"].getDynamicObject()->setProperty("output.gain", 1); });
    mutated([](auto& v) { v["tones"][0]["parameters"].getDynamicObject()->setProperty("effects.bypass", 0); });
    mutated([](auto& v) { v["tones"][0]["parameters"].getDynamicObject()->setProperty("a.drive", "0.5"); });
    mutated([](auto& v) { v["tones"][0]["parameters"].getDynamicObject()->setProperty("a.drive", true); });
    mutated([](auto& v) { v["tones"][0]["parameters"].getDynamicObject()->setProperty("a.drive", 5); });
    mutated([](auto& v) { v["tones"][0]["parameters"].getDynamicObject()->setProperty("a.synth.wave", 1.5); });
    mutated([](auto& v) { v["tones"][0]["parameters"].getDynamicObject()->setProperty("a.delay.sync", .5); });
    mutated([](auto& v) { v["tones"][0]["parameters"].getDynamicObject()->removeProperty("tone.mode"); });
    mutated([](auto& v) { v["tones"][0]["parameters"].getDynamicObject()->setProperty("tone.mode", .5); });
    mutated([](auto& v) { v["tones"][0]["parameters"].getDynamicObject()->setProperty("tone.mode", 2); });
    mutated([](auto& v) { v["tones"][0]["parameters"].getDynamicObject()->removeProperty("b.correction.note.b"); });
    mutated([](auto& v) { v["tones"][0]["parameters"].getDynamicObject()->setProperty("a.correction.note.c", .5); });
    mutated([](auto& v) { v["tones"][0]["parameters"].getDynamicObject()->setProperty("a.correction.note.cs", 2); });
    mutated([](auto& v) { v["tones"][0]["parameters"].getDynamicObject()->setProperty("a.correction.note.d", true); });
    mutated([](auto& v) { v["tones"][0]["parameters"].getDynamicObject()->setProperty("a.correction.note.db", 1); });
    mutated([](auto& v) { v["tones"][0]["order"].getArray()->set(0, "delay"); v["tones"][0]["order"].getArray()->set(1, "delay"); });
    mutated([](auto& v) { v["tones"][0]["order"].getArray()->set(0, "unknown"); });
    rejects(good.replace("\"version\": 3", "\"version\": 18446744073709551617"));
    const auto firstNumber = juce::JSON::toString(root["tones"][0]["parameters"]["a.drive"], true);
    for (const auto* large : { "18446744073709551616", "-18446744073709551616", "100000000000000000000e-20", "1e4294967296", "1e-4294967296" })
        rejects(good.replace("\"a.drive\": " + firstNumber, "\"a.drive\": " + juce::String(large)));
    rejects(good.replace("\"a.drive\": " + firstNumber, "\"a.drive\": 0.0000000000000000015e18"));
    Document underflow;
    check(parse(good.replace("\"a.drive\": " + firstNumber, "\"a.drive\": 1e-999"), underflow).wasOk()
          && underflow.tones[0].snapshot.values[amp::sideIndex(0, amp::Drive)] == 0.f, "Decimal underflow differs across platforms");
    const auto waveNumber = juce::JSON::toString(root["tones"][0]["parameters"]["a.synth.wave"], true);
    rejects(good.replace("\"a.synth.wave\": " + waveNumber, "\"a.synth.wave\": 0.0000000000000000001"));
    rejects(good + " trailing");
    rejects(good + good);
    rejects(good.replace("\"format\":", "\"format\":\"amp-playground\",\"format\":"));
    rejects(good.replace("\"format\":", "\"for\\u006dat\":\"amp-playground\",\"format\":"));
    rejects(juce::String::repeatedString("[", 17) + "0" + juce::String::repeatedString("]", 17));
    rejects(juce::String::repeatedString(" ", static_cast<int>(maxFileBytes + 1)));
    rejects("{\"name\":\"\\ud800\"}");
    rejects("{\"name\":\"\\udfff\"}");
    rejects(good.replace(juce::JSON::toString(juce::var(fixture(false).name), true), "\"Good\\u0000evil\""));
    rejects("{\"name\":\"\\x41\"}");
    rejects("{\"name\":01}");
    rejects("{\"name\":.1}");
    rejects("{\"name\":1.}");
    rejects("{\"name\":NaN}");
    rejects("{\"name\":true,}");
    auto boundary = root.clone();
    boundary["tones"][0]["parameters"].getDynamicObject()->setProperty("a.reverb.mix", 0.800000011920929);
    Document decoded;
    check(parse(juce::JSON::toString(boundary), decoded).wasOk(), "Float32 boundary noise rejected");
    check(decoded.tones[0].snapshot.values[amp::sideIndex(0, amp::ReverbMix)] == .8f, "Boundary value was not clamped");
}
void selfTest() {
    for (const bool bank : { false, true }) {
        const auto original = fixture(bank);
        Document parsed;
        const auto json = encode(original);
        check(juce::JSON::parse(json)["version"] == juce::var(3), "New files must identify the pitch correction schema");
        check(!json.contains("output.gain") && !json.contains("effects.bypass"), "Monitoring state leaked into export");
        check(parse(json, parsed).wasOk(), "Valid file rejected"); same(original, parsed);
        check(compatibilityNote(parsed, amp::Mode::Live).contains("Studio"), "Live pitch limitation missing");
        check(compatibilityNote(parsed, amp::Mode::Studio).isEmpty(), "Native Studio compatibility warning spurious");
        parsed.origin = "browser";
        check(compatibilityNote(parsed, amp::Mode::Studio).contains("different"), "Browser/native timbre distinction missing");
        for (const int legacyVersion : { 1, 2 }) {
            auto legacy = juce::JSON::parse(json);
            legacy.getDynamicObject()->setProperty("version", legacyVersion);
            const auto legacyCount = legacyVersion == 1 ? amp::legacyParameterCount : amp::preCorrectionParameterCount;
            for (auto& tone : *legacy["tones"].getArray())
                for (std::size_t i = legacyCount; i < amp::parameterCount; ++i)
                    tone["parameters"].getDynamicObject()->removeProperty(amp::parameterSpecs()[i].id);
            auto expected = original;
            const auto defaults = amp::defaultValues();
            for (auto& tone : expected.tones)
                for (std::size_t i = legacyCount; i < amp::parameterCount; ++i)
                    tone.snapshot.values[i] = defaults[i];
            Document migrated;
            check(parse(juce::JSON::toString(legacy), migrated).wasOk(), "A valid legacy sound or bank was rejected");
            same(expected, migrated);
            check(juce::JSON::parse(encode(migrated))["version"] == juce::var(3), "Legacy files were not upgraded on export");
        }
    }
    auto correctionOnly = fixture(false);
    for (int side = 0; side < 2; ++side) {
        correctionOnly.tones[0].snapshot.values[amp::sideIndex(side, amp::PitchEnabled)] = 0.f;
        correctionOnly.tones[0].snapshot.values[amp::correctionIndex(side, amp::CorrectionEnabled)] = 1.f;
        for (int note = 0; note < 12; ++note) correctionOnly.tones[0].snapshot.values[amp::correctionNoteIndex(side, note)] = 0.f;
    }
    Document emptyKeyboard;
    check(parse(encode(correctionOnly), emptyKeyboard).wasOk(), "An empty correction keyboard was rejected");
    same(correctionOnly, emptyKeyboard);
    check(compatibilityNote(emptyKeyboard, amp::Mode::Live).contains("Studio"), "Live correction limitation missing without pitch shifting");
    malformed();
    const auto whitespace = juce::String::fromUTF8(u8"\ufeff\u00a0\u3000");
    auto padded = fixture(false);
    padded.name = padded.tones[0].name = whitespace + juce::String::repeatedString("a", 40) + whitespace;
    Document normalized;
    check(parse(encode(padded), normalized).wasOk(), "Unicode name boundaries rejected");
    check(normalized.name == juce::String::repeatedString("a", 40)
          && normalized.tones[0].name == normalized.name, "Name trimming depends on host locale");
    auto invalid = fixture(false); invalid.tones.clear();
    juce::String output = "unchanged";
    check(write(invalid, output).failed() && output == "unchanged", "Failed export modified output");
    std::cout << "Preset codec: roundtrip, complete parameters, routing, Unicode, limits, strict JSON and atomic rejection passed\n";
}
}
int main(int argc, char** argv) {
    try {
        if (argc == 3 && juce::String(argv[1]) == "--write-fixtures") {
            const juce::File directory = juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]);
            check(directory.createDirectory().wasOk(), "Could not create fixture directory");
            check(directory.getChildFile("native-preset.amp-preset.json").replaceWithText(encode(fixture(false))), "Could not write native preset fixture");
            check(directory.getChildFile("native-bank.amp-bank.json").replaceWithText(encode(fixture(true))), "Could not write native bank fixture");
            return 0;
        }
        if (argc == 5 && juce::String(argv[1]) == "--import" && juce::String(argv[3]) == "--export") {
            const auto input = juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]);
            check(input.existsAsFile() && input.getSize() <= static_cast<juce::int64>(maxFileBytes), "Input file missing or too large");
            Document document;
            const auto status = parse(input.loadFileAsString(), document);
            if (status.failed()) throw std::runtime_error(status.getErrorMessage().toStdString());
            check(juce::File::getCurrentWorkingDirectory().getChildFile(argv[4]).replaceWithText(encode(document)), "Could not write roundtrip file");
            return 0;
        }
        check(argc == 1, "Unknown preset-test arguments");
        selfTest();
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
