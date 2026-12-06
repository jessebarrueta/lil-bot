#include "PresetFile.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <set>
#include <string>

namespace amp::presetfile {
namespace {
constexpr const char* stageIds[] = { "gate", "compressor", "synth", "pitch", "drive", "filter", "delay", "reverb" };
juce::Result fail(const juce::String& message) { return juce::Result::fail(message); }

// Bounded framing rejects duplicate keys, trailing data and invalid escaped
// Unicode before JUCE parses the same document. Escaped keys compare decoded.
class JsonFraming {
public:
    explicit JsonFraming(const juce::String& text) : input(text.toStdString()) {}
    bool valid() {
        space();
        if (!value(0) || (space(), position != input.size())) return false;
        normalized.append(input, copied, input.size() - copied);
        return true;
    }
    juce::String normalizedJSON() const { return juce::String::fromUTF8(normalized.data(), static_cast<int>(normalized.size())); }
private:
    std::string input, normalized;
    std::size_t position = 0, copied = 0;
    void space() { while (position < input.size() && (input[position] == ' ' || input[position] == '\n' || input[position] == '\r' || input[position] == '\t')) ++position; }
    bool take(char c) { if (position < input.size() && input[position] == c) { ++position; return true; } return false; }
    static bool digit(char c) { return c >= '0' && c <= '9'; }
    int hex4() {
        if (position + 4 > input.size()) return -1;
        int code = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = input[position++];
            const int n = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (n < 0) return -1;
            code = code * 16 + n;
        }
        return code;
    }
    bool string(juce::String* decoded = nullptr) {
        const auto start = position;
        if (!take('"')) return false;
        while (position < input.size()) {
            const auto c = static_cast<unsigned char>(input[position++]);
            if (c == '"') {
                if (decoded != nullptr) {
                    const auto quoted = juce::String::fromUTF8(input.data() + start, static_cast<int>(position - start));
                    const auto parsed = juce::JSON::fromString(quoted);
                    if (!parsed.isString()) return false;
                    *decoded = parsed.toString();
                }
                return true;
            }
            if (c < 0x20) return false;
            if (c != '\\') continue;
            if (position == input.size()) return false;
            const char escape = input[position++];
            if (escape == 'u') {
                const int code = hex4();
                // NUL could truncate a JUCE string before name validation.
                if (code <= 0 || (code >= 0xdc00 && code <= 0xdfff)) return false;
                if (code >= 0xd800 && code <= 0xdbff) {
                    if (!take('\\') || !take('u')) return false;
                    const int low = hex4();
                    if (low < 0xdc00 || low > 0xdfff) return false;
                }
            } else if (std::string("\"\\/bfnrt").find(escape) == std::string::npos) return false;
        }
        return false;
    }
    bool number() {
        const auto tokenStart = position;
        take('-');
        if (position == input.size()) return false;
        const auto integerStart = position;
        if (!take('0')) {
            if (input[position] < '1' || input[position] > '9') return false;
            while (position < input.size() && digit(input[position])) ++position;
        }
        // JUCE accumulates the integer portion in int64 before switching to
        // floating point. Bound it first, even for a later exponent/fraction.
        if (position - integerStart > 18) return false;
        if (take('.')) {
            const auto start = position;
            while (position < input.size() && digit(input[position])) ++position;
            if (start == position) return false;
        }
        if (take('e') || take('E')) {
            if (!take('+')) take('-');
            const auto start = position;
            while (position < input.size() && digit(input[position])) ++position;
            // JUCE's decimal reader accumulates this portion in a signed int.
            if (start == position || position - start > 3) return false;
        }
        // Canonical scientific notation avoids JUCE counting leading decimal
        // zeros against its significant-digit limit. Parse with the C locale
        // explicitly so preset numbers do not depend on the user's locale.
        std::istringstream reader(input.substr(tokenStart, position - tokenStart));
        reader.imbue(std::locale::classic());
        double decoded = 0.0;
        reader >> decoded;
        // libc++ and MSVC flag decimal underflow-to-zero as a conversion
        // failure; libstdc++ accepts it. JSON/JavaScript represents it as zero.
        // Syntax is already checked, and overflow cannot saturate to zero.
        if (!reader.eof() || reader.bad() || !std::isfinite(decoded)
            || (reader.fail() && decoded != 0.0)) return false;
        std::ostringstream writer;
        writer.imbue(std::locale::classic());
        writer << std::scientific << std::setprecision(std::numeric_limits<double>::max_digits10 - 1) << decoded;
        normalized.append(input, copied, tokenStart - copied);
        normalized += writer.str();
        copied = position;
        return true;
    }
    bool value(int depth) {
        space();
        if (position == input.size()) return false;
        if (input[position] == '"') return string();
        if (input[position] == '{' || input[position] == '[') {
            if (depth >= 16) return false;
            const bool object = take('{');
            if (!object) ++position;
            const char end = object ? '}' : ']';
            space();
            if (take(end)) return true;
            std::set<juce::String> keys;
            do {
                space();
                if (object) {
                    juce::String key;
                    if (!string(&key) || !keys.insert(key).second) return false;
                    space();
                    if (!take(':')) return false;
                }
                if (!value(depth + 1)) return false;
                space();
                if (take(end)) return true;
            } while (take(','));
            return false;
        }
        for (const char* literal : { "true", "false", "null" }) {
            const std::string token(literal);
            if (input.compare(position, token.size(), token) == 0) { position += token.size(); return true; }
        }
        return number();
    }
};
bool exactKeys(const juce::var& value, std::initializer_list<const char*> names) {
    const auto* object = value.getDynamicObject();
    if (object == nullptr || object->getProperties().size() != static_cast<int>(names.size())) return false;
    for (const auto* name : names) if (!object->hasProperty(juce::Identifier(name))) return false;
    return true;
}
bool numeric(const juce::var& value) { return value.isInt() || value.isInt64() || value.isDouble(); }
bool validName(const juce::var& value, juce::String& name) {
    if (!value.isString()) return false;
    name = trimName(value.toString());
    if (name.isEmpty() || name.length() > 40) return false;
    for (auto c : value.toString()) if (c < 0x20 || (c >= 0x7f && c <= 0x9f) || (c >= 0xd800 && c <= 0xdfff)) return false;
    return true;
}
juce::Result decodeTone(const juce::var& value, Tone& tone, int fileVersion) {
    if (!exactKeys(value, { "name", "parameters", "order" })) return fail("Each sound must contain only name, parameters and order.");
    if (!validName(value["name"], tone.name)) return fail("Sound names must contain 1-40 characters and no control characters.");
    const auto parameters = value["parameters"];
    const auto* object = parameters.getDynamicObject();
    const auto count = fileVersion == 1 ? amp::legacyParameterCount
        : fileVersion == 2 ? amp::preCorrectionParameterCount : amp::parameterCount;
    if (object == nullptr || object->getProperties().size() != static_cast<int>(count - 2)) return fail("The sound must include every portable parameter exactly once.");
    tone.snapshot.values = amp::defaultValues();
    const auto& specs = amp::parameterSpecs();
    for (std::size_t i = 0; i < count; ++i) {
        if (i == amp::OutputGain || i == amp::EffectsBypass) continue;
        const auto& spec = specs[i];
        const auto item = parameters[spec.id];
        if (!numeric(item)) return fail(juce::String("Missing or nonnumeric parameter: ") + spec.id);
        const double number = static_cast<double>(item);
        const double lower = spec.minimum, upper = spec.maximum;
        const double epsilon = std::max(1e-7, (upper - lower) * 1e-7);
        if (!std::isfinite(number) || number < lower - epsilon || number > upper + epsilon
            || (spec.kind != amp::ParameterKind::Continuous && number != std::round(number)))
            return fail(juce::String("Parameter is outside its supported range: ") + spec.id);
        tone.snapshot.values[i] = static_cast<float>(std::clamp(number, lower, upper));
    }
    const auto* order = value["order"].getArray();
    if (order == nullptr || order->size() != 8) return fail("Effect order must contain all eight stages.");
    for (int i = 0; i < 8; ++i) {
        const auto& stage = order->getReference(i);
        if (!stage.isString()) return fail("Effect order contains an invalid stage.");
        int found = -1;
        for (int j = 0; j < 8; ++j) if (stage.toString() == stageIds[j]) found = j;
        if (found < 0) return fail("Effect order contains an unknown stage.");
        tone.snapshot.order[static_cast<std::size_t>(i)] = static_cast<amp::Stage>(found);
    }
    if (!amp::validOrder(tone.snapshot.order)) return fail("Effect order repeats a stage.");
    return juce::Result::ok();
}
juce::var encodeTone(const Tone& tone) {
    auto* fields = new juce::DynamicObject;
    const auto& specs = amp::parameterSpecs();
    for (std::size_t i = 0; i < specs.size(); ++i)
        if (i != amp::OutputGain && i != amp::EffectsBypass)
            fields->setProperty(specs[i].id, static_cast<double>(tone.snapshot.values[i]));
    juce::Array<juce::var> order;
    for (auto stage : tone.snapshot.order) {
        const auto index = static_cast<unsigned>(stage);
        order.add(index < 8 ? stageIds[index] : "invalid");
    }
    auto* object = new juce::DynamicObject;
    object->setProperty("name", tone.name);
    object->setProperty("parameters", juce::var(fields));
    object->setProperty("order", juce::var(order));
    return juce::var(object);
}
}
juce::String trimName(const juce::String& text) {
    // ECMAScript WhiteSpace + LineTerminator; independent of the host locale.
    const auto whitespace = juce::String::fromUTF8(u8" \t\n\r\v\f\u00a0\u1680\u2000\u2001\u2002\u2003\u2004\u2005\u2006\u2007\u2008\u2009\u200a\u2028\u2029\u202f\u205f\u3000\ufeff");
    return text.trimCharactersAtStart(whitespace).trimCharactersAtEnd(whitespace);
}
juce::Result parse(const juce::String& text, Document& output) {
    if (text.isEmpty() || text.getNumBytesAsUTF8() > maxFileBytes) return fail("Choose an Amp Playground sound or bank file smaller than 128 KiB.");
    JsonFraming framing(text);
    if (!framing.valid()) return fail("Invalid JSON: check the file syntax, numeric limits, duplicate keys and nesting.");
    juce::var root;
    if (juce::JSON::parse(framing.normalizedJSON(), root).failed()) return fail("This file is not valid JSON.");
    if (!exactKeys(root, { "format", "version", "kind", "name", "origin", "tones" })) return fail("This is not a complete Amp Playground preset file.");
    if (!root["format"].isString() || root["format"].toString() != "amp-playground") return fail("This file belongs to a different preset format.");
    if (!numeric(root["version"]) || (static_cast<double>(root["version"]) != 1.0
        && static_cast<double>(root["version"]) != 2.0 && static_cast<double>(root["version"]) != version))
        return fail("This preset format version is not supported. Update Amp Playground to read newer files.");
    const int fileVersion = static_cast<int>(root["version"]);
    Document result;
    if (!root["kind"].isString() || (root["kind"].toString() != "preset" && root["kind"].toString() != "bank")) return fail("Choose a sound file or a five-slot bank file.");
    result.isBank = root["kind"].toString() == "bank";
    if (!validName(root["name"], result.name)) return fail("File names must contain 1-40 characters and no control characters.");
    if (!root["origin"].isString()) return fail("The file must identify its sound engine.");
    result.origin = root["origin"].toString();
    if (result.origin != "browser" && result.origin != "native-live" && result.origin != "native-studio") return fail("This file uses an unrecognized sound engine.");
    const auto* tones = root["tones"].getArray();
    if (tones == nullptr || tones->size() != (result.isBank ? 5 : 1)) return fail("A sound file contains one sound; a bank contains exactly five sounds.");
    for (const auto& value : *tones) {
        Tone tone;
        const auto status = decodeTone(value, tone, fileVersion);
        if (status.failed()) return status;
        result.tones.push_back(std::move(tone));
    }
    output = std::move(result);
    return juce::Result::ok();
}
juce::Result write(const Document& document, juce::String& output) {
    auto* root = new juce::DynamicObject;
    root->setProperty("format", "amp-playground");
    root->setProperty("version", version);
    root->setProperty("kind", document.isBank ? "bank" : "preset");
    root->setProperty("name", document.name);
    root->setProperty("origin", document.origin);
    juce::Array<juce::var> tones;
    for (const auto& tone : document.tones) tones.add(encodeTone(tone));
    root->setProperty("tones", juce::var(tones));
    const auto text = juce::JSON::toString(juce::var(root), false) + "\n";
    Document check;
    const auto status = parse(text, check);
    if (status.failed()) return status;
    output = text;
    return juce::Result::ok();
}
const char* nativeOrigin(bool studio) noexcept { return studio ? "native-studio" : "native-live"; }
juce::String compatibilityNote(const Document& document, amp::Mode target) {
    juce::String note;
    if (document.origin == "browser") note = "Settings are preserved. Browser and native drive, room and dynamics can sound different.";
    if (target == amp::Mode::Live) {
        bool usesPitch = false;
        for (const auto& tone : document.tones)
            for (int side = 0; side < 2; ++side)
                usesPitch = usesPitch || tone.snapshot.values[amp::sideIndex(side, amp::PitchEnabled)] > .5f
                    || tone.snapshot.values[amp::correctionIndex(side, amp::CorrectionEnabled)] > .5f;
        if (usesPitch) {
            if (note.isNotEmpty()) note += " ";
            note += "Live keeps pitch-shift and pitch-correction settings but does not process that original-audio stage. Open this file in Studio to hear it.";
        }
    }
    return note;
}
}
