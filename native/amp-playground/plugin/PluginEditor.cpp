#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "CameraCompanion.h"
#include "Parameters.h"
#include "PresetFile.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace {
using APVTS = juce::AudioProcessorValueTreeState;

const juce::Colour paper(0xfff6f5f0), panel(0xfffbfaf6), ink(0xff29332e);
const juce::Colour muted(0xff65705f), line(0xffd9ddd1), orange(0xffd6512c);
const juce::Colour paleOrange(0xfff6e3d6), sage(0xffecefe5), dark(0xff29342e);
const juce::Colour pitchInput(0xff328a98);
constexpr const char* pitchClassLabels[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

juce::String pitchName(int midiNote) {
    return juce::String(pitchClassLabels[(std::size_t)(midiNote % 12)]) + juce::String(midiNote / 12 - 1);
}

void drawPitchTarget(juce::Graphics& g, juce::Point<float> centre, float radius, bool filled) {
    juce::Path diamond;
    diamond.startNewSubPath(centre.x, centre.y - radius);
    diamond.lineTo(centre.x + radius, centre.y);
    diamond.lineTo(centre.x, centre.y + radius);
    diamond.lineTo(centre.x - radius, centre.y);
    diamond.closeSubPath();
    if (filled) g.fillPath(diamond);
    else g.strokePath(diamond, juce::PathStrokeType(1.f));
}

juce::Font font(float size, bool bold = false) {
    return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
}

const std::array<int, 6>& performanceNumpadKeys() {
    static const std::array<int, 6> keys { juce::KeyPress::numberPad0, juce::KeyPress::numberPad1, juce::KeyPress::numberPad2,
                                          juce::KeyPress::numberPad3, juce::KeyPress::numberPad4, juce::KeyPress::numberPad5 };
    return keys;
}

class AmpLookAndFeel final : public juce::LookAndFeel_V4 {
public:
    AmpLookAndFeel() {
        setColour(juce::Label::textColourId, ink);
        setColour(juce::Slider::textBoxTextColourId, orange.darker(0.16f));
        setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour(juce::Slider::textBoxHighlightColourId, paleOrange);
        setColour(juce::ComboBox::textColourId, ink);
        setColour(juce::ComboBox::backgroundColourId, panel);
        setColour(juce::ComboBox::outlineColourId, line);
        setColour(juce::PopupMenu::backgroundColourId, panel);
        setColour(juce::PopupMenu::textColourId, ink);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, paleOrange);
        setColour(juce::PopupMenu::highlightedTextColourId, ink);
        setColour(juce::TextEditor::backgroundColourId, panel);
        setColour(juce::TextEditor::textColourId, ink);
        setColour(juce::TextEditor::highlightColourId, paleOrange);
        setColour(juce::TextEditor::outlineColourId, line);
        setColour(juce::TextEditor::focusedOutlineColourId, orange);
        setColour(juce::TooltipWindow::backgroundColourId, ink);
        setColour(juce::TooltipWindow::textColourId, paper);
        setColour(juce::TooltipWindow::outlineColourId, ink);
        setColour(juce::ResizableWindow::backgroundColourId, paper);
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& b,
                              const juce::Colour&, bool over, bool down) override {
        auto area = b.getLocalBounds().toFloat().reduced(0.7f);
        const bool selected = b.getToggleState();
        const bool tab = b.getProperties().getWithDefault("tab", false);
        auto fill = selected ? (tab ? ink : paleOrange) : panel;
        if (over) fill = fill.interpolatedWith(selected && tab ? juce::Colours::white : orange, 0.06f);
        if (down) fill = fill.darker(0.06f);
        if (!b.isEnabled()) fill = fill.withAlpha(0.55f);
        g.setColour(fill);
        g.fillRoundedRectangle(area, tab ? 16.f : 7.f);
        g.setColour((selected ? (tab ? ink : orange.withAlpha(0.65f)) : line)
                        .withMultipliedAlpha(b.isEnabled() ? 1.f : 0.55f));
        g.drawRoundedRectangle(area, tab ? 16.f : 7.f, 1.f);
        if (b.hasKeyboardFocus(true)) {
            g.setColour(orange);
            g.drawRoundedRectangle(area.reduced(2.f), tab ? 14.f : 5.f, 1.5f);
        }
    }

    void drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool) override {
        const bool selectedTab = b.getToggleState() && b.getProperties().getWithDefault("tab", false);
        const bool stage = b.getProperties().getWithDefault("chainStage", false);
        if (stage) {
            g.setColour(b.getToggleState() ? orange : muted.withAlpha(0.75f));
            const auto cy = (float)b.getHeight() * 0.5f;
            for (int row = -1; row <= 1; ++row)
                for (int column = 0; column < 2; ++column)
                    g.fillEllipse(7.5f + (float)column * 4.f, cy + (float)row * 4.f - 1.f, 2.f, 2.f);
        }
        g.setColour((selectedTab ? paper : ink).withAlpha(b.isEnabled() ? 1.f : 0.4f));
        g.setFont(font(b.getProperties().getWithDefault("small", false) ? 11.8f : 13.f, true));
        auto text = b.getLocalBounds().reduced(7, 2);
        if (stage) text.removeFromLeft(13);
        g.drawFittedText(b.getButtonText(), text, juce::Justification::centred, 1);
    }

    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& button, bool over, bool) override {
        const bool on = button.getToggleState();
        const bool comparison = button.getProperties().getWithDefault("compare", false);
        const auto opacity = button.isEnabled() ? 1.f : 0.4f;
        auto bounds = button.getLocalBounds().toFloat();
        if (comparison) {
            g.setColour((on ? paleOrange : panel).withAlpha(opacity));
            g.fillRoundedRectangle(bounds.reduced(0.5f), 8.f);
            g.setColour((on ? orange : line).withAlpha(opacity));
            g.drawRoundedRectangle(bounds.reduced(0.5f), 8.f, 1.f);
        }
        const float x = comparison ? 12.f : juce::jmax(2.f, (bounds.getWidth() - 70.f) * 0.5f);
        const float y = (bounds.getHeight() - 18.f) * 0.5f;
        g.setColour((on ? orange : (over ? line.darker(0.08f) : line)).withAlpha(opacity));
        g.fillRoundedRectangle(x, y, 32.f, 18.f, 9.f);
        g.setColour(panel.withAlpha(opacity));
        g.fillEllipse(x + (on ? 17.f : 3.f), y + 3.f, 12.f, 12.f);
        g.setColour(ink.withAlpha(opacity));
        g.setFont(font(12.5f, true));
        g.drawText(comparison ? "Clean" : (on ? "On" : "Off"),
                   juce::Rectangle<float>(x + 39.f, y - 1.f, bounds.getWidth() - x - 42.f, 20.f),
                   juce::Justification::centredLeft);
        if (button.hasKeyboardFocus(true)) {
            g.setColour(orange);
            g.drawRoundedRectangle(bounds.reduced(1.f), 7.f, 1.4f);
        }
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float proportion, float startAngle, float endAngle, juce::Slider& slider) override {
        auto bounds = juce::Rectangle<float>((float)x, (float)y, (float)width, (float)height).reduced(2.f);
        const auto radius = juce::jmax(6.f, juce::jmin(34.f, juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f - 2.f));
        const auto centre = bounds.getCentre();
        const auto angle = startAngle + proportion * (endAngle - startAngle);
        const auto opacity = slider.isEnabled() ? 1.f : 0.35f;
        juce::Path arc;
        arc.addCentredArc(centre.x, centre.y, radius, radius, 0.f, startAngle, endAngle, true);
        g.setColour(line.withAlpha(opacity));
        g.strokePath(arc, juce::PathStrokeType(3.f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        juce::Path active;
        active.addCentredArc(centre.x, centre.y, radius, radius, 0.f, startAngle, angle, true);
        g.setColour(orange.withAlpha(opacity));
        g.strokePath(active, juce::PathStrokeType(3.f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const auto knobRadius = radius - 4.f;
        auto knob = juce::Rectangle<float>(centre.x - knobRadius, centre.y - knobRadius, knobRadius * 2.f, knobRadius * 2.f);
        g.setColour(ink.withAlpha(0.10f * opacity));
        g.fillEllipse(knob.translated(0.f, 2.f));
        g.setGradientFill(juce::ColourGradient(ink.brighter(0.17f).withAlpha(opacity), centre.x, knob.getY(),
                                              ink.darker(0.18f).withAlpha(opacity), centre.x, knob.getBottom(), false));
        g.fillEllipse(knob);
        g.setColour(juce::Colours::white.withAlpha(0.12f * opacity));
        g.drawEllipse(knob.reduced(1.f), 1.f);
        const juce::Point<float> inside(centre.x + std::sin(angle) * knobRadius * 0.48f,
                                         centre.y - std::cos(angle) * knobRadius * 0.48f);
        const juce::Point<float> outside(centre.x + std::sin(angle) * knobRadius * 0.82f,
                                          centre.y - std::cos(angle) * knobRadius * 0.82f);
        g.setColour(paper.withAlpha(opacity));
        g.drawLine(juce::Line<float>(inside, outside), 2.6f);
        if (slider.hasKeyboardFocus(true)) {
            g.setColour(orange.withAlpha(0.7f));
            g.drawEllipse(knob.expanded(3.f), 1.f);
        }
    }

    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float, float, juce::Slider::SliderStyle,
                          juce::Slider& slider) override {
        const bool morph = slider.getProperties().getWithDefault("morph", false);
        const auto cy = (float)y + (float)height * 0.5f;
        const auto rail = juce::Rectangle<float>((float)x, cy - (morph ? 3.f : 2.f), (float)width, morph ? 6.f : 4.f);
        g.setColour(morph ? juce::Colour(0xff647066) : line);
        g.fillRoundedRectangle(rail, 3.f);
        g.setColour(orange);
        g.fillRoundedRectangle(rail.withWidth(juce::jmax(0.f, sliderPos - (float)x)), 3.f);
        if (morph) {
            g.setColour(paper.withAlpha(0.23f));
            for (int i = 0; i <= 8; ++i) {
                const float tx = (float)x + width * (float)i / 8.f;
                g.fillRect(tx - 0.5f, cy + 13.f, 1.f, i % 2 == 0 ? 5.f : 3.f);
            }
            auto cap = juce::Rectangle<float>(sliderPos - 17.f, cy - 13.f, 34.f, 26.f);
            g.setColour(juce::Colours::black.withAlpha(0.25f));
            g.fillRoundedRectangle(cap.translated(0.f, 2.f), 4.f);
            g.setGradientFill(juce::ColourGradient(orange.brighter(0.22f), cap.getX(), cy,
                                                  orange.darker(0.1f), cap.getRight(), cy, false));
            g.fillRoundedRectangle(cap, 4.f);
            g.setColour(juce::Colour(0xffffc19b));
            g.fillRoundedRectangle(sliderPos - 1.f, cy - 9.f, 2.f, 18.f, 1.f);
            g.setColour(juce::Colours::white.withAlpha(0.2f));
            g.drawRoundedRectangle(cap.reduced(0.5f), 4.f, 1.f);
        } else {
            g.setColour(ink);
            g.fillEllipse(sliderPos - 6.f, cy - 6.f, 12.f, 12.f);
            g.setColour(panel);
            g.fillEllipse(sliderPos - 2.f, cy - 2.f, 4.f, 4.f);
        }
    }

    juce::Label* createSliderTextBox(juce::Slider& slider) override {
        auto* label = juce::LookAndFeel_V4::createSliderTextBox(slider);
        label->setFont(font(12.5f, true));
        label->setColour(juce::Label::textColourId, orange.darker(0.16f));
        label->setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack);
        label->setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        label->setColour(juce::TextEditor::textColourId, ink);
        label->setColour(juce::TextEditor::backgroundColourId, panel);
        return label;
    }

    void drawComboBox(juce::Graphics& g, int width, int height, bool, int, int, int, int,
                      juce::ComboBox& box) override {
        auto bounds = juce::Rectangle<float>(0.5f, 0.5f, (float)width - 1.f, (float)height - 1.f);
        g.setColour(panel.withAlpha(box.isEnabled() ? 1.f : 0.45f));
        g.fillRoundedRectangle(bounds, 7.f);
        g.setColour(box.hasKeyboardFocus(true) ? orange : line);
        g.drawRoundedRectangle(bounds, 7.f, 1.f);
        const float cx = width - 15.f, cy = height * 0.5f;
        juce::Path arrow;
        arrow.startNewSubPath(cx - 3.5f, cy - 1.5f);
        arrow.lineTo(cx, cy + 2.f);
        arrow.lineTo(cx + 3.5f, cy - 1.5f);
        g.setColour(muted.withAlpha(box.isEnabled() ? 1.f : 0.4f));
        g.strokePath(arrow, juce::PathStrokeType(1.5f));
    }

    juce::Font getComboBoxFont(juce::ComboBox&) override { return font(12.5f, true); }
    void positionComboBoxText(juce::ComboBox& box, juce::Label& label) override {
        label.setBounds(9, 1, box.getWidth() - 30, box.getHeight() - 2);
        label.setFont(getComboBoxFont(box));
    }
};

// Keep a full button-sized drag target while retaining ordinary click selection
// and JUCE's keyboard/accessibility button behavior below the drag threshold.
class StageButton final : public juce::TextButton {
public:
    StageButton() {
        getProperties().set("small", true);
        getProperties().set("chainStage", true);
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    }

    std::function<void(const juce::MouseEvent&)> onStagePress, onStageDragStart, onStageDragMove, onStageDragEnd;
    std::function<void()> onStagePressEnd;

    void mouseDown(const juce::MouseEvent& event) override {
        if (!event.mods.isLeftButtonDown() || event.mods.isPopupMenu()) return;
        grabKeyboardFocus();
        pressed = true;
        dragged = cancelled = false;
        if (onStagePress) onStagePress(event);
        juce::TextButton::mouseDown(event);
    }

    void mouseDrag(const juce::MouseEvent& event) override {
        if (!pressed || cancelled) return;
        if (!dragged && event.getDistanceFromDragStart() >= 6) {
            dragged = true;
            setState(buttonNormal);
            if (onStageDragStart) onStageDragStart(event);
        }
        if (cancelled) return;
        if (dragged) {
            if (onStageDragMove) onStageDragMove(event);
        } else juce::TextButton::mouseDrag(event);
    }

    void mouseUp(const juce::MouseEvent& event) override {
        if (!pressed) return;
        const bool wasDrag = dragged || cancelled;
        const bool finish = dragged && !cancelled;
        pressed = dragged = cancelled = false;
        if (wasDrag) setState(buttonNormal); // A drop must not also click the newly labelled button.
        const juce::Component::SafePointer<StageButton> safeThis(this);
        juce::TextButton::mouseUp(event);
        if (safeThis == nullptr) return;
        if (finish && onStageDragEnd) onStageDragEnd(event);
        else if (onStagePressEnd) onStagePressEnd();
    }

    void cancelDrag() {
        if (!pressed) return;
        cancelled = true;
        dragged = false;
        setState(buttonNormal);
    }

private:
    bool pressed = false, dragged = false, cancelled = false;
};

juce::String parameterLabel(std::size_t index) {
    if (index >= 3 && index < 53) {
        constexpr const char* labels[] = {
            "Drive / fuzz", "Tone", "Echo blend", "Feedback", "Echo time", "Tempo sync", "Beat division",
            "Reverb", "Transpose", "Semitones", "Fine tune", "Pitch blend", "Guitar synth", "Synth blend",
            "Oscillator 1", "Octave 1", "Oscillator 2", "Octave 2", "Detune 2", "Osc. balance", "Filter cutoff",
            "Resonance", "Attack", "Release", "Glide"
        };
        return labels[(index - 3) % amp::sideParameterCount];
    }
    constexpr const char* dynamicsLabels[] = {
        "Noise gate", "Threshold", "Attack", "Hold", "Release", "Compressor", "Threshold",
        "Ratio", "Attack", "Release", "Makeup"
    };
    if (index >= 53 && index < 64) return dynamicsLabels[index - 53];
    if (index >= amp::preCorrectionParameterCount) {
        constexpr const char* correctionLabels[] { "Correction", "Amount", "Retune speed" };
        const auto control = (index - amp::preCorrectionParameterCount) % amp::correctionParameterCount;
        if (control < 3) return correctionLabels[control];
    }
    return amp::parameterSpecs()[index].name;
}

bool isFraction(std::size_t index) {
    const auto& spec = amp::parameterSpecs()[index];
    if (spec.kind != amp::ParameterKind::Continuous) return false;
    return spec.minimum == 0.f && spec.maximum <= 1.f
        && juce::String(spec.unit) != "s";
}

bool isTime(std::size_t index) {
    auto id = juce::String(amp::parameterSpecs()[index].id);
    return id.endsWith(".time") || id.endsWith(".attack") || id.endsWith(".release")
        || id.endsWith(".hold") || id.endsWith(".glide") || id.endsWith(".correction.speed");
}

juce::String formattedValue(std::size_t index, double value) {
    const auto& spec = amp::parameterSpecs()[index];
    const juce::String id(spec.id);
    if (id.endsWith(".cutoff")) return value >= 1000.0 ? juce::String(value / 1000.0, 2) + " kHz" : juce::String(value, 0) + " Hz";
    if (isTime(index)) return juce::String(value * 1000.0, value < 0.01 ? 1 : 0) + " ms";
    if (id.endsWith(".octave") || id.endsWith(".octave2")) return (value > 0.0 ? "+" : "") + juce::String(value, 0) + " oct";
    if (id.endsWith(".semitones")) return (value > 0.0 ? "+" : "") + juce::String(value, 0) + " st";
    if (id.endsWith(".cents") || id.endsWith(".detune")) return (value > 0.0 ? "+" : "") + juce::String(value, 0) + " ct";
    if (id.endsWith(".threshold") || id.endsWith(".makeup")) return juce::String(value, 1) + " dB";
    if (id.endsWith(".ratio")) return juce::String(value, 1) + ":1";
    if (id.endsWith(".resonance")) return juce::String(value, 2) + " Q";
    if (id.endsWith(".oscMix")) return juce::String((1.0 - value) * 100.0, 0) + " / " + juce::String(value * 100.0, 0);
    if (isFraction(index)) return juce::String(value * 100.0, 0) + "%";
    return juce::String(value, spec.kind == amp::ParameterKind::Integer ? 0 : 2);
}

double parsedValue(std::size_t index, juce::String text) {
    const auto value = text.getDoubleValue();
    if (isTime(index)) return text.trim().endsWithIgnoreCase("s") && !text.containsIgnoreCase("ms") ? value : value * 0.001;
    if (juce::String(amp::parameterSpecs()[index].id).endsWith(".cutoff")) return text.containsIgnoreCase("k") ? value * 1000.0 : value;
    if (juce::String(amp::parameterSpecs()[index].id).endsWith(".oscMix")) {
        if (text.contains("/")) return text.fromFirstOccurrenceOf("/", false, false).getDoubleValue() * 0.01;
        return value * 0.01;
    }
    return isFraction(index) ? value * 0.01 : value;
}

juce::String parameterHelp(std::size_t index) {
    const juce::String id(amp::parameterSpecs()[index].id);
    if (id.endsWith(".oscMix")) return "Balance oscillator 1 against oscillator 2. Both follow the same detected guitar note.";
    if (id.endsWith(".synth.mix")) return "Blend the incoming guitar with this side's synthesized voice.";
    if (id.endsWith(".synth.enabled")) return "Resynthesize single-note guitar with two oscillators. Chord notes are not tracked independently.";
    if (id.endsWith(".pitch.mix")) return "Blend the incoming audio with the Pitch stage's corrected and/or transposed audio. Shared by Correction and Transpose. Studio adds fixed processing latency.";
    if (id.endsWith(".correction.enabled")) return "In Studio, tune single-note guitar or voice toward the nearest allowed note. Notes apply in every octave, after any manual transposition. Selecting no notes bypasses correction.";
    if (id.endsWith(".correction.amount")) return "How far the detected pitch moves toward an allowed note. 100% reaches the target; smaller values retain more of the original tuning. Pitch blend controls the audio mix.";
    if (id.endsWith(".correction.speed")) return "Time for the correction to approach its target. Lower values respond faster; higher values ease into the note. This does not change Studio's fixed latency.";
    if (id.endsWith(".delay.sync")) return "Follow the DAW tempo. Manual echo time is the fallback when the host supplies no tempo.";
    if (id.endsWith(".delay.division")) return "Echo spacing in quarter-note beats: 1/16, 1/8, dotted 1/8, 1/4, dotted 1/4, or 1/2.";
    if (id.endsWith(".synth.glide")) return "Smooth transitions between detected notes. This response time is separate from fixed plug-in latency.";
    if (id.endsWith(".synth.octave") || id.endsWith(".synth.octave2")) return "Shift this oscillator one octave down, leave it at the detected note, or shift one octave up.";
    return juce::String(amp::parameterSpecs()[index].name) + ". Drag to change, hold Shift for fine adjustments, or double-click to reset. Click the value to type.";
}

// Host updates only paint the control. Only direct control events update a
// preset tab, so playing automation never overwrites its saved settings.
class EditorSliderAttachment final : private juce::Slider::Listener {
public:
    EditorSliderAttachment(juce::RangedAudioParameter& parameter, juce::Slider& control,
                           std::function<void(float)> userEdit)
        : slider(control), onUserEdit(std::move(userEdit)),
          attachment(parameter, [this](float value) { slider.setValue(value, juce::dontSendNotification); }) {
        const auto range = parameter.getNormalisableRange();
        juce::NormalisableRange<double> sliderRange(range.start, range.end,
            [range](double, double, double value) { return (double)range.convertFrom0to1((float)value); },
            [range](double, double, double value) { return (double)range.convertTo0to1((float)value); },
            [range](double, double, double value) { return (double)range.snapToLegalValue((float)value); });
        sliderRange.interval = range.interval;
        sliderRange.skew = range.skew;
        sliderRange.symmetricSkew = range.symmetricSkew;
        slider.setNormalisableRange(sliderRange);
        slider.setDoubleClickReturnValue(true, parameter.convertFrom0to1(parameter.getDefaultValue()));
        attachment.sendInitialUpdate();
        slider.addListener(this);
    }
    ~EditorSliderAttachment() override { slider.removeListener(this); }
private:
    void sliderValueChanged(juce::Slider*) override {
        const auto value = (float)slider.getValue();
        if (dragging) attachment.setValueAsPartOfGesture(value);
        else attachment.setValueAsCompleteGesture(value);
        onUserEdit(value);
    }
    void sliderDragStarted(juce::Slider*) override { dragging = true; attachment.beginGesture(); }
    void sliderDragEnded(juce::Slider*) override { attachment.endGesture(); dragging = false; }
    juce::Slider& slider;
    std::function<void(float)> onUserEdit;
    juce::ParameterAttachment attachment;
    bool dragging = false;
};

class ParameterControl final : public juce::Component {
public:
    ParameterControl(AmpAudioProcessor& processor, std::size_t parameterIndex) : index(parameterIndex) {
        auto& state = processor.parameters;
        const auto& spec = amp::parameterSpecs()[index];
        auto& parameter = *state.getParameter(spec.id);
        auto userEdit = [&processor, parameterIndex](float value) { processor.recordEditorParameterEdit(parameterIndex, value); };
        setTitle(spec.name);
        label.setText(parameterLabel(index), juce::dontSendNotification);
        label.setFont(font(11.8f, true));
        label.setJustificationType(juce::Justification::centred);
        label.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(label);

        if (spec.kind == amp::ParameterKind::Boolean) {
            toggle.setButtonText(parameterLabel(index));
            toggle.setTooltip(parameterHelp(index));
            toggle.setTitle(spec.name);
            addAndMakeVisible(toggle);
            attachment = std::make_unique<juce::ParameterAttachment>(parameter, [this](float value) {
                toggle.setToggleState(value > 0.5f, juce::dontSendNotification);
            });
            toggle.onClick = [this, userEdit] {
                const auto value = toggle.getToggleState() ? 1.f : 0.f;
                attachment->setValueAsCompleteGesture(value);
                userEdit(value);
            };
        } else if (spec.kind == amp::ParameterKind::Choice) {
            const juce::String id(spec.id);
            const juce::StringArray labels = id.endsWith(".division")
                ? juce::StringArray { "1/16", "1/8", "Dotted 1/8", "1/4", "Dotted 1/4", "1/2" }
                : juce::StringArray { "Saw", "Square", "Triangle", "Sine" };
            choice.addItemList(labels, 1);
            choice.setTooltip(parameterHelp(index));
            choice.setTitle(spec.name);
            addAndMakeVisible(choice);
            attachment = std::make_unique<juce::ParameterAttachment>(parameter, [this](float value) {
                choice.setSelectedItemIndex(juce::roundToInt(value), juce::dontSendNotification);
            });
            choice.onChange = [this, userEdit] {
                const auto value = (float)choice.getSelectedItemIndex();
                attachment->setValueAsCompleteGesture(value);
                userEdit(value);
            };
        } else {
            slider.setColour(juce::Slider::textBoxTextColourId, orange.darker(0.16f));
            slider.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
            slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            slider.setColour(juce::Slider::textBoxHighlightColourId, paleOrange);
            slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f,
                                        juce::MathConstants<float>::pi * 2.75f, true);
            slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 88, 20);
            slider.setScrollWheelEnabled(false);
            slider.setVelocityModeParameters(1.0, 1, 0.0, true);
            slider.setTooltip(parameterHelp(index));
            slider.setTitle(spec.name);
            addAndMakeVisible(slider);
            sliderAttachment = std::make_unique<EditorSliderAttachment>(parameter, slider, userEdit);
            slider.textFromValueFunction = [parameterIndex](double value) { return formattedValue(parameterIndex, value); };
            slider.valueFromTextFunction = [parameterIndex](const juce::String& text) { return parsedValue(parameterIndex, text); };
            slider.updateText();
        }
        if (attachment) attachment->sendInitialUpdate();
    }

    void resized() override {
        auto area = getLocalBounds().reduced(4, 0);
        label.setBounds(area.removeFromTop(21));
        if (amp::parameterSpecs()[index].kind == amp::ParameterKind::Boolean) toggle.setBounds(area.withHeight(34).withY(area.getY() + juce::jmax(0, (area.getHeight() - 34) / 2 - 7)));
        else if (amp::parameterSpecs()[index].kind == amp::ParameterKind::Choice) choice.setBounds(area.withHeight(34).withY(area.getY() + juce::jmax(0, (area.getHeight() - 34) / 2 - 7)));
        else slider.setBounds(area);
    }

    const std::size_t index;
private:
    juce::Label label;
    juce::Slider slider;
    juce::ToggleButton toggle;
    juce::ComboBox choice;
    std::unique_ptr<EditorSliderAttachment> sliderAttachment;
    std::unique_ptr<juce::ParameterAttachment> attachment;
};

class NoteButton final : public juce::ToggleButton {
public:
    void configure(int pitchClass, const juce::String& title) {
        black = pitchClass == 1 || pitchClass == 3 || pitchClass == 6 || pitchClass == 8 || pitchClass == 10;
        setButtonText(pitchClassLabels[pitchClass]);
        setTitle(title);
        setName(title);
        setDescription("Allow " + getButtonText() + " as a pitch-correction target in every octave. This key does not play a note. A blue circle shows incoming pitch; an orange diamond shows its correction target.");
        setTooltip("Allow " + getButtonText() + " in every octave. Click or press Space to toggle. Blue circle: incoming pitch. Orange diamond: correction target. These keys do not play notes.");
        setClickingTogglesState(true);
        setWantsKeyboardFocus(true);
        setExplicitFocusOrder(pitchClass + 1);
    }

    void setPitchRoles(bool incoming, bool destination) {
        if (input == incoming && target == destination) return;
        input = incoming;
        target = destination;
        // Transient rendering only: never toggle the key, change its accessible
        // name, or send a parameter/accessibility announcement for every note.
        repaint();
    }

    void paintButton(juce::Graphics& g, bool highlighted, bool down) override {
        const auto bounds = getLocalBounds().toFloat().reduced(0.5f);
        const bool allowed = getToggleState();
        auto fill = black ? (allowed ? dark : muted.darker(0.12f)) : (allowed ? paper : sage);
        if (input) fill = fill.interpolatedWith(pitchInput, black ? 0.32f : 0.14f);
        if (highlighted || down) fill = fill.interpolatedWith(orange, down ? 0.22f : 0.10f);
        g.setColour(fill);
        g.fillRoundedRectangle(bounds, 3.f);
        g.setColour(hasKeyboardFocus(false) ? orange : black ? ink : line.darker(0.12f));
        g.drawRoundedRectangle(bounds.reduced(0.5f), 3.f, hasKeyboardFocus(false) ? 2.f : 1.f);

        const auto marker = juce::Rectangle<float>(bounds.getCentreX() - 4.f, bounds.getBottom() - 28.f, 8.f, 4.f);
        g.setColour(allowed ? orange : (black ? paper.withAlpha(0.45f) : muted.withAlpha(0.5f)));
        if (allowed) g.fillRoundedRectangle(marker, 2.f);
        else g.drawRoundedRectangle(marker.reduced(0.5f), 1.5f, 1.f);
        g.setColour(black ? paper : (allowed ? ink : muted));
        g.setFont(font(black ? 10.5f : 11.5f, true));
        g.drawText(getButtonText(), getLocalBounds().removeFromBottom(23), juce::Justification::centred);

        // White-key roles sit below overlapping sharps. Black-key roles use a
        // separate top row, keeping even a sharp label clear at minimum size.
        // Both remain visible when input and target share a pitch class.
        const float roleY = black ? bounds.getY() + 5.5f : bounds.getBottom() - 11.5f;
        if (input) {
            g.setColour(pitchInput);
            g.fillEllipse(bounds.getX() + 2.7f, roleY - 2.8f, 5.6f, 5.6f);
            g.fillRoundedRectangle(bounds.getX() + 2.5f, bounds.getBottom() - 3.f,
                                   bounds.getWidth() - 5.f, 2.f, 1.f);
        }
        if (target) {
            g.setColour(orange);
            drawPitchTarget(g, { bounds.getRight() - 5.5f, roleY }, 3.1f, true);
        }
    }

    bool keyPressed(const juce::KeyPress& key) override {
        if (key.getKeyCode() == juce::KeyPress::spaceKey || key.getKeyCode() == juce::KeyPress::returnKey) {
            triggerClick();
            return true;
        }
        return juce::ToggleButton::keyPressed(key);
    }
private:
    bool black = false, input = false, target = false;
};

class PitchReadout final : public juce::Component {
public:
    explicit PitchReadout(const juce::String& prefix) {
        setTitle(prefix + "Live pitch readout");
        setDescription("Pitch entering this side's Pitch stage. Blue circle: nearest incoming note. Orange diamond: allowed correction target. The keyboard applies to every octave.");
        inputLabel.setTitle(prefix + "Pitch input");
        targetLabel.setTitle(prefix + "Pitch target");
        for (auto* label : { &inputLabel, &targetLabel }) {
            label->setFont(font(10.5f, true));
            label->setColour(juce::Label::textColourId, ink);
            label->setInterceptsMouseClicks(false, false);
            label->setTooltip("Blue circle: nearest pitch entering the Pitch stage. Orange diamond: allowed destination when correction is active. Play one note at a time.");
            addAndMakeVisible(*label);
        }
        setInterceptsMouseClicks(false, false);
        setReading(-1, -1);
    }

    void setReading(int incoming, int destination, const juce::String& inactiveText = {}) {
        if (inputNote == incoming && targetNote == destination && idleText == inactiveText) return;
        inputNote = incoming;
        targetNote = destination;
        idleText = inactiveText;
        inputLabel.setText(inputNote >= 0 ? "Input " + pitchName(inputNote)
            : idleText.isNotEmpty() ? idleText : juce::String::fromUTF8("Listening\xE2\x80\xA6"), juce::dontSendNotification);
        targetLabel.setText(targetNote >= 0 ? "Target " + pitchName(targetNote) : juce::String::fromUTF8("Target \xE2\x80\x94"), juce::dontSendNotification);
        repaint();
    }

    void resized() override {
        auto row = getLocalBounds();
        inputLabel.setBounds(row.removeFromLeft(row.getWidth() / 2).withTrimmedLeft(13));
        targetLabel.setBounds(row.withTrimmedLeft(13));
    }

    void paint(juce::Graphics& g) override {
        const auto cy = (float)getHeight() * 0.5f;
        g.setColour(pitchInput);
        const juce::Rectangle<float> circle(3.f, cy - 2.8f, 5.6f, 5.6f);
        if (inputNote >= 0) g.fillEllipse(circle);
        else g.drawEllipse(circle, 1.f);
        g.setColour(orange);
        drawPitchTarget(g, { (float)(getWidth() / 2) + 6.f, cy }, 3.3f, targetNote >= 0);
    }

private:
    juce::Label inputLabel, targetLabel;
    juce::String idleText;
    int inputNote = -2, targetNote = -2;
};

class AllowedNotesKeyboard final : public juce::Component {
public:
    AllowedNotesKeyboard(AmpAudioProcessor& owner, int sideIndex)
        : processor(owner), side(sideIndex), pitchReadout(sideIndex == 0 ? "A " : "B ") {
        const auto prefix = juce::String(side == 0 ? "A " : "B ");
        setTitle(prefix + "Allowed notes keyboard");
        heading.setText("Allowed notes", juce::dontSendNotification);
        heading.setFont(font(11.5f, true));
        heading.setColour(juce::Label::textColourId, ink);
        heading.setTooltip("Orange bars allow notes in every octave. Blue circles show incoming pitch at the Pitch stage; orange diamonds show correction targets.");
        heading.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(heading);
        summary.setFont(font(10.5f));
        summary.setColour(juce::Label::textColourId, muted);
        summary.setTitle(prefix + "Allowed notes status");
        summary.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(summary);
        addChildComponent(pitchReadout);
        pitchReadout.setVisible(processor.isStudio());
        allNotes.setTitle(prefix + "All notes");
        allNotes.setTooltip("Allow all twelve pitch classes in every octave.");
        allNotes.getProperties().set("small", true);
        allNotes.onClick = [this] {
            for (int pitchClass = 0; pitchClass < 12; ++pitchClass)
                if (!keys[(std::size_t)pitchClass].getToggleState()) edit(pitchClass, true);
        };
        addAndMakeVisible(allNotes);
        for (int pitchClass = 0; pitchClass < 12; ++pitchClass) {
            const auto pc = (std::size_t)pitchClass;
            const auto index = amp::correctionNoteIndex(side, pitchClass);
            const auto& spec = amp::parameterSpecs()[index];
            keys[pc].configure(pitchClass, spec.name);
            addAndMakeVisible(keys[pc]);
            attachments[pc] = std::make_unique<juce::ParameterAttachment>(*processor.parameters.getParameter(spec.id),
                [this, pc](float value) {
                    keys[pc].setToggleState(value > 0.5f, juce::dontSendNotification);
                    refreshSummary();
                });
            keys[pc].onClick = [this, pitchClass, pc] { edit(pitchClass, keys[pc].getToggleState()); };
            attachments[pc]->sendInitialUpdate();
        }
        refreshSummary();
    }

    void setPitchReading(const amp::PitchReading& reading, const juce::String& inactiveText = {}) {
        const bool valid = std::isfinite(reading.frequency) && reading.frequency > 0.f
            && std::isfinite(reading.confidence) && reading.confidence > 0.f;
        const int incoming = valid ? juce::jlimit(0, 127, juce::roundToInt(69.f + 12.f * std::log2(reading.frequency / 440.f))) : -1;
        const int target = valid && reading.targetNote >= 0 && reading.targetNote <= 127 ? reading.targetNote : -1;
        for (int pc = 0; pc < 12; ++pc)
            keys[(std::size_t)pc].setPitchRoles(incoming >= 0 && incoming % 12 == pc, target >= 0 && target % 12 == pc);
        pitchReadout.setReading(incoming, target, inactiveText);
    }

    void resized() override {
        auto bounds = getLocalBounds();
        auto header = bounds.removeFromTop(22);
        allNotes.setBounds(header.removeFromRight(76));
        header.removeFromRight(6);
        heading.setBounds(header);
        if (processor.isStudio()) pitchReadout.setBounds(bounds.removeFromBottom(18));
        summary.setBounds(bounds.removeFromBottom(18));
        bounds.removeFromTop(4);
        bounds.removeFromBottom(2);
        constexpr int whites[] { 0, 2, 4, 5, 7, 9, 11 };
        for (int i = 0; i < 7; ++i) {
            const int left = bounds.getX() + i * bounds.getWidth() / 7;
            const int right = bounds.getX() + (i + 1) * bounds.getWidth() / 7;
            keys[(std::size_t)whites[i]].setBounds(left, bounds.getY(), right - left - 1, bounds.getHeight());
        }
        constexpr int blacks[] { 1, 3, 6, 8, 10 };
        constexpr int boundaries[] { 1, 2, 4, 5, 6 };
        const int blackWidth = juce::jmax(21, juce::roundToInt((float)bounds.getWidth() / 7.f * 0.61f));
        const int blackHeight = juce::jmax(36, juce::roundToInt((float)bounds.getHeight() * 0.62f));
        for (int i = 0; i < 5; ++i) {
            auto& key = keys[(std::size_t)blacks[i]];
            key.setBounds(bounds.getX() + boundaries[i] * bounds.getWidth() / 7 - blackWidth / 2,
                          bounds.getY(), blackWidth, blackHeight);
            key.toFront(false);
        }
    }

private:
    void edit(int pitchClass, bool allowed) {
        const auto pc = (std::size_t)pitchClass;
        const auto value = allowed ? 1.f : 0.f;
        attachments[pc]->setValueAsCompleteGesture(value);
        processor.recordEditorParameterEdit(amp::correctionNoteIndex(side, pitchClass), value);
        refreshSummary();
    }

    void refreshSummary() {
        int allowed = 0;
        for (const auto& key : keys) if (key.getToggleState()) ++allowed;
        const juce::String text = allowed == 0 ? "No notes selected; correction bypassed."
            : processor.isStudio() ? juce::String(allowed) + " / 12 allowed. Applies in every octave."
                                   : juce::String(allowed) + " / 12 allowed. Saved for Studio.";
        summary.setText(text, juce::dontSendNotification);
        summary.setColour(juce::Label::textColourId, allowed == 0 ? orange.darker(0.2f) : muted);
        allNotes.setEnabled(allowed < 12);
    }

    AmpAudioProcessor& processor;
    const int side;
    juce::Label heading, summary;
    PitchReadout pitchReadout;
    juce::TextButton allNotes { "All notes" };
    std::array<NoteButton, 12> keys;
    std::array<std::unique_ptr<juce::ParameterAttachment>, 12> attachments;
};

class SlotButton final : public juce::Button {
public:
    explicit SlotButton(int number) : juce::Button("Slot " + juce::String(number)), slotNumber(number) {
        setRadioGroupId(410);
    }
    void setSlotName(const juce::String& name) {
        if (name != soundName) {
            soundName = name;
            setTitle("Preset " + juce::String(slotNumber) + ": " + name);
            repaint();
        }
    }
    void setStoring(bool value) { if (storing != value) { storing = value; repaint(); } }
    void paintButton(juce::Graphics& g, bool over, bool down) override {
        auto bounds = getLocalBounds().toFloat().reduced(0.5f);
        const bool selected = getToggleState();
        g.setColour((storing ? paleOrange.withAlpha(0.65f) : selected ? ink : panel).darker(down ? 0.05f : 0.f));
        g.fillRoundedRectangle(bounds, 9.f);
        g.setColour(storing || selected || over ? orange.withAlpha(0.75f) : line);
        g.drawRoundedRectangle(bounds, 9.f, 1.f);
        if (selected) {
            g.setColour(orange);
            g.fillRoundedRectangle(bounds.getX() + 12.f, bounds.getBottom() - 4.f, bounds.getWidth() - 24.f, 3.f, 1.5f);
        }
        g.setColour(selected ? paper : storing ? orange.darker(0.15f) : ink);
        g.setFont(font(17.f, true));
        g.drawText(juce::String(slotNumber), 10, 6, 19, getHeight() - 12, juce::Justification::centredLeft);
        g.setFont(font(10.8f, true));
        g.drawFittedText(storing ? "Store here" : soundName, 32, 5, getWidth() - 39, getHeight() - 10,
                         juce::Justification::centredLeft, 2, 0.75f);
        if (hasKeyboardFocus(true)) {
            g.setColour(orange);
            g.drawRoundedRectangle(bounds.reduced(2.f), 6.f, 1.4f);
        }
    }
private:
    const int slotNumber;
    juce::String soundName;
    bool storing = false;
};

class LevelMeter final : public juce::Component {
public:
    void setLevels(float input, float output) {
        const auto nextIn = juce::jmax(input, inputLevel * 0.83f);
        const auto nextOut = juce::jmax(output, outputLevel * 0.83f);
        if (std::abs(nextIn - inputLevel) > 0.0001f || std::abs(nextOut - outputLevel) > 0.0001f) {
            inputLevel = nextIn; outputLevel = nextOut; repaint();
        }
    }
    void paint(juce::Graphics& g) override {
        const float levels[] { inputLevel, outputLevel };
        for (int row = 0; row < 2; ++row) {
            g.setFont(font(9.f, true));
            g.setColour(muted);
            g.drawText(row == 0 ? "IN" : "OUT", 0, row * 16, 27, 14, juce::Justification::centredLeft);
            const auto amount = juce::jlimit(0.f, 1.f, (juce::Decibels::gainToDecibels(levels[row], -60.f) + 60.f) / 60.f);
            const float segmentWidth = (getWidth() - 30.f) / 16.f;
            for (int i = 0; i < 16; ++i) {
                const bool lit = (i + 1) / 16.f <= amount;
                g.setColour(lit ? (i >= 14 ? orange : ink.withAlpha(0.75f)) : line);
                g.fillRoundedRectangle(30.f + segmentWidth * i, (float)row * 16.f + 4.f, segmentWidth - 2.f, 7.f, 1.f);
            }
        }
    }
private:
    float inputLevel = 0.f, outputLevel = 0.f;
};

void setGestureValue(APVTS& parameters, const char* id, float physical) {
    if (auto* parameter = parameters.getParameter(id)) {
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->convertTo0to1(physical));
        parameter->endChangeGesture();
    }
}

void drawBrand(juce::Graphics& g, juce::Rectangle<float> area) {
    g.setColour(ink);
    g.fillRoundedRectangle(area, 9.f);
    g.setColour(orange);
    g.fillRoundedRectangle(area.getX() + 10.f, area.getY() - 4.f, area.getWidth() - 20.f, 5.f, 2.f);
    const float diameter = (area.getWidth() - 19.f) * 0.5f;
    for (int y = 0; y < 2; ++y) for (int x = 0; x < 2; ++x) {
        const auto speaker = juce::Rectangle<float>(area.getX() + 7.f + x * (diameter + 5.f),
                                                     area.getY() + 7.f + y * (diameter + 5.f), diameter, diameter);
        g.setColour(juce::Colour(0xffe6dfc9));
        g.fillEllipse(speaker);
        g.setColour(ink.withAlpha(0.7f));
        for (int stripe = 1; stripe < 4; ++stripe) {
            const auto sy = speaker.getY() + stripe * diameter / 4.f;
            const auto inset = stripe == 2 ? 0.f : 1.f;
            g.drawLine(speaker.getX() + inset, sy, speaker.getRight() - inset, sy, 1.3f);
        }
    }
}

} // namespace

struct AmpAudioProcessorEditor::Impl : private juce::KeyListener {
    AmpLookAndFeel look;
    AmpAudioProcessorEditor& editor;
    AmpAudioProcessor& processor;
    juce::TooltipWindow tooltip;
    juce::ComboBox library;
    juce::TextButton storeButton { "Store" }, auditionA { "Hear A" }, auditionB { "Hear B" };
    juce::TextButton singleButton { "Single" }, blendButton { "Blend" };
    juce::Label presetHeading, presetHint;
    juce::ToggleButton clean;
    juce::Slider morph, output;
    juce::Label morphReadout, status, outputLabel;
    LevelMeter meter;
    std::array<std::unique_ptr<SlotButton>, 5> slots;
    std::array<juce::TextButton, 7> pages;
    juce::TextButton cameraOpen { "Open camera companion" }, cameraDisconnect { "Disconnect" };
    juce::TextButton keyboardToggle { "Shortcuts on" }, keyboardFocus { "Focus for keys" };
    juce::Label cameraStatus, cameraMessage, keyboardHint, gestureReadout, lastAction;
    CameraCompanion::State cameraState;
    juce::TextEditor soundFileName, bankFileName;
    juce::TextButton renameSound { "Rename current" }, exportSound { "Export sound..." }, importSound { "Import sound..." };
    juce::TextButton exportBank { "Export bank..." }, importBank { "Import bank..." }, copyDiagnostics { "Copy diagnostic report" };
    juce::Label soundFileMessage, bankFileMessage;
    std::unique_ptr<juce::FileChooser> fileChooser;
    bool fileDialogOpen = false;
    juce::String autoSoundName, autoBankName;
    std::array<StageButton, 8> stages;
    juce::TextButton earlier { "Earlier" }, later { "Later" };
    std::array<std::unique_ptr<ParameterControl>, amp::parameterCount> controls;
    std::array<std::unique_ptr<AllowedNotesKeyboard>, 2> noteKeyboards;
    std::array<juce::TextButton, 2> correctionViews, transposeViews;
    std::array<bool, 2> showingCorrection {{ true, true }};
    std::unique_ptr<EditorSliderAttachment> morphAttachment;
    std::unique_ptr<APVTS::SliderAttachment> outputAttachment;
    std::unique_ptr<APVTS::ButtonAttachment> cleanAttachment;
    std::vector<std::size_t> visibleLeft, visibleRight;
    juce::Rectangle<int> headerBounds, bankBounds, modeBounds, morphBounds, pageBounds, leftPanel, rightPanel, chainBounds, footerBounds;
    amp::Order shownOrder = amp::defaultOrder;
    amp::Stage selectedStage = amp::Stage::Synth;
    amp::Order dragOrder = amp::defaultOrder;
    int dragSource = -1, dragBoundary = -1, dragEditingSlot = -1;
    std::uint64_t dragPerformanceSerial = 0, dragSnapshotRevision = 0;
    juce::String dragPresetName;
    int page = 0;
    bool storing = false;
    bool singleMode = false;
    int statusTicks = 0;
    juce::String transientStatus;
    std::uint64_t lastPerformanceSerial = 0;
    std::array<bool, 6> heldPerformanceKeys {};
    std::array<bool, 2> pitchMonitorEnabled {};
    std::array<std::uint64_t, 2> pitchMonitorStartSerial {};
    std::uint64_t lastPitchReadingSerial = 0;
    double lastPitchReadingTime = 0.0;

    Impl(AmpAudioProcessorEditor& e, AmpAudioProcessor& p)
        : editor(e), processor(p), tooltip(&e, 700) {
        editor.setLookAndFeel(&look);
        editor.setOpaque(true);
        editor.setWantsKeyboardFocus(true);
        editor.addKeyListener(this);
        lastPerformanceSerial = processor.getPerformanceCommandSerial();
        for (std::size_t i = 3; i < amp::ToneMode; ++i) {
            controls[i] = std::make_unique<ParameterControl>(processor, i);
            editor.addChildComponent(*controls[i]);
        }
        for (int side = 0; side < 2; ++side) {
            const auto s = (std::size_t)side;
            for (auto parameter : { amp::CorrectionEnabled, amp::CorrectionAmount, amp::CorrectionSpeed }) {
                const auto index = amp::correctionIndex(side, parameter);
                controls[index] = std::make_unique<ParameterControl>(processor, index);
                editor.addChildComponent(*controls[index]);
            }
            noteKeyboards[s] = std::make_unique<AllowedNotesKeyboard>(processor, side);
            editor.addChildComponent(*noteKeyboards[s]);
            const auto prefix = juce::String(side == 0 ? "A " : "B ");
            correctionViews[s].setButtonText("Correction");
            correctionViews[s].setTitle(prefix + "Correction controls");
            correctionViews[s].setTooltip("Show pitch-correction controls and allowed notes. Correction and Transpose can run together in Studio.");
            correctionViews[s].onClick = [this, s] { showingCorrection[s] = true; selectPage(3); };
            transposeViews[s].setButtonText("Transpose");
            transposeViews[s].setTitle(prefix + "Transpose controls");
            transposeViews[s].setTooltip("Show semitone and fine-tuning controls. Switching this view does not turn either pitch effect off.");
            transposeViews[s].onClick = [this, s] { showingCorrection[s] = false; selectPage(3); };
            for (auto* button : { &correctionViews[s], &transposeViews[s] }) {
                button->getProperties().set("small", true);
                editor.addChildComponent(*button);
            }
        }

        library.setTitle("Factory sound library");
        library.setTooltip("Choose a starting sound for the selected preset tab. This replaces that tab's saved sound.");
        library.setTextWhenNothingSelected("Choose a sound...");
        for (std::size_t i = 0; i < amp::factoryPresets().size(); ++i) {
            const auto& preset = amp::factoryPresets()[i];
            const bool needsPitch = preset.snapshot.values[amp::sideIndex(0, amp::PitchEnabled)] > 0.5f
                || preset.snapshot.values[amp::sideIndex(1, amp::PitchEnabled)] > 0.5f;
            const bool unavailable = needsPitch && !processor.isStudio();
            library.addItem(juce::String(preset.name) + (unavailable ? " (Studio)" : ""), (int)i + 1);
            library.setItemEnabled((int)i + 1, !unavailable);
        }
        library.onChange = [this] {
            if (library.getSelectedId() > 0) {
                processor.chooseFactoryForEditingSlot(library.getSelectedId() - 1);
                flashStatus("Loaded " + processor.getPresetName() + (processor.getEditingSlot() >= 0
                    ? ". Edits stay in this preset tab." : ". Use Store to put this sound in a preset tab."));
                refresh();
            }
        };
        editor.addAndMakeVisible(library);

        for (int i = 0; i < 5; ++i) {
            slots[(std::size_t)i] = std::make_unique<SlotButton>(i + 1);
            slots[(std::size_t)i]->setTooltip("Open preset " + juce::String(i + 1) + ". Your control edits are kept in this tab.");
            slots[(std::size_t)i]->onClick = [this, i] {
                syncPerformanceCommand();
                if (storing) {
                    processor.storeSlot(i);
                    setStoring(false);
                    flashStatus("Current sound stored in slot " + juce::String(i + 1) + ". Saved with this DAW project.");
                } else {
                    processor.recallSlot(i);
                    flashStatus("Slot " + juce::String(i + 1) + ": " + processor.getSlotName(i));
                }
                refresh();
            };
            editor.addAndMakeVisible(*slots[(std::size_t)i]);
        }
        storeButton.setTooltip("Store the complete current sound into one of the five project-saved performance slots.");
        storeButton.onClick = [this] { syncPerformanceCommand(); setStoring(!storing); };
        editor.addAndMakeVisible(storeButton);

        presetHeading.setFont(font(15.f, true));
        presetHeading.setColour(juce::Label::textColourId, ink);
        presetHeading.setTitle("Preset editing context");
        presetHint.setFont(font(10.5f));
        presetHint.setColour(juce::Label::textColourId, muted);
        presetHint.setTitle("Preset editing status");
        editor.addAndMakeVisible(presetHeading);
        editor.addAndMakeVisible(presetHint);
        for (auto* button : { &singleButton, &blendButton }) {
            button->setRadioGroupId(411);
            editor.addAndMakeVisible(*button);
        }
        singleButton.setTitle("Single preset mode");
        blendButton.setTitle("Blend preset mode");
        singleButton.setTooltip("Play one effect chain. Tone B and the blend position stay saved for later.");
        blendButton.setTooltip("Blend Tone A and Tone B with the Morph slider. Customize each chain below.");
        singleButton.onClick = [this] { setMode(false); };
        blendButton.onClick = [this] { setMode(true); };

        clean.getProperties().set("compare", true);
        clean.setTitle("Clean comparison");
        clean.setTooltip("Compare with the clean guitar. Output level stays active. Studio keeps its fixed latency compensation.");
        editor.addAndMakeVisible(clean);
        cleanAttachment = std::make_unique<APVTS::ButtonAttachment>(processor.parameters, "effects.bypass", clean);

        morph.setSliderStyle(juce::Slider::LinearHorizontal);
        morph.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        morph.getProperties().set("morph", true);
        morph.setTitle("Morph between Tone A and Tone B");
        morph.setTooltip("Blend two independently processed effect chains. This control records and follows DAW automation.");
        morph.setScrollWheelEnabled(false);
        editor.addAndMakeVisible(morph);
        morphAttachment = std::make_unique<EditorSliderAttachment>(*processor.parameters.getParameter("morph"), morph,
            [this](float value) { processor.recordEditorParameterEdit(amp::Morph, value); });
        morphReadout.setColour(juce::Label::textColourId, paper);
        morphReadout.setJustificationType(juce::Justification::centredRight);
        morphReadout.setFont(font(12.5f, true));
        editor.addAndMakeVisible(morphReadout);
        auditionA.onClick = [this] { editMorph(0.f); };
        auditionB.onClick = [this] { editMorph(1.f); };
        for (auto* button : { &auditionA, &auditionB }) {
            button->getProperties().set("small", true);
            editor.addAndMakeVisible(*button);
        }
        auditionA.setTooltip("Move Morph fully to Tone A. This change can be recorded as automation.");
        auditionB.setTooltip("Move Morph fully to Tone B. This change can be recorded as automation.");

        output.setColour(juce::Slider::textBoxTextColourId, orange.darker(0.16f));
        output.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        output.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        output.setColour(juce::Slider::textBoxHighlightColourId, paleOrange);
        output.setSliderStyle(juce::Slider::LinearHorizontal);
        output.setTextBoxStyle(juce::Slider::TextBoxRight, false, 42, 22);
        output.setScrollWheelEnabled(false);
        output.setTitle("Output level");
        output.setTooltip("Final output gain, expressed as a percentage of unity gain.");
        editor.addAndMakeVisible(output);
        outputAttachment = std::make_unique<APVTS::SliderAttachment>(processor.parameters, "output.gain", output);
        output.textFromValueFunction = [](double value) { return juce::String(value * 100.0, 0) + "%"; };
        output.valueFromTextFunction = [](const juce::String& text) { return text.getDoubleValue() * 0.01; };
        output.updateText();
        outputLabel.setText("OUTPUT", juce::dontSendNotification);
        outputLabel.setFont(font(9.5f, true));
        outputLabel.setColour(juce::Label::textColourId, muted);
        editor.addAndMakeVisible(outputLabel);
        editor.addAndMakeVisible(meter);

        constexpr const char* pageTitles[] { "Effects", "Synth voice", "Synth shape", "Pitch / tune", "Dynamics", "Camera / keys", "Presets" };
        for (int i = 0; i < (int)pages.size(); ++i) {
            pages[(std::size_t)i].setButtonText(pageTitles[i]);
            pages[(std::size_t)i].getProperties().set("tab", true);
            pages[(std::size_t)i].onClick = [this, i] { selectPage(i); };
            editor.addAndMakeVisible(pages[(std::size_t)i]);
        }

        for (auto* field : { &soundFileName, &bankFileName }) {
            field->setMultiLine(false);
            field->setReturnKeyStartsNewLine(false);
            field->setInputRestrictions(40);
            field->setFont(font(14.f));
            field->setSelectAllWhenFocused(true);
            field->setColour(juce::TextEditor::backgroundColourId, paper);
            field->setColour(juce::TextEditor::textColourId, ink);
            field->setColour(juce::TextEditor::outlineColourId, line);
            field->setColour(juce::TextEditor::focusedOutlineColourId, orange);
            editor.addChildComponent(*field);
        }
        soundFileName.setTitle("Sound file name");
        bankFileName.setTitle("Performance bank name");
        autoSoundName = processor.getPresetName();
        if (autoSoundName.endsWith(" *")) autoSoundName = autoSoundName.dropLastCharacters(2);
        autoBankName = processor.getBankName();
        soundFileName.setText(autoSoundName, false);
        bankFileName.setText(autoBankName, false);
        renameSound.onClick = [this] {
            juce::String message;
            if (processor.renameCurrentPreset(soundFileName.getText(), message)) {
                setStoring(false);
                lastPerformanceSerial = processor.getPerformanceCommandSerial();
                autoSoundName = processor.getPresetName();
                soundFileName.setText(autoSoundName, false);
            }
            showFileMessage(false, message);
            refresh();
        };
        exportSound.onClick = [this] { choosePresetFile(false, false); };
        importSound.onClick = [this] { choosePresetFile(true, false); };
        exportBank.onClick = [this] { choosePresetFile(false, true); };
        importBank.onClick = [this] { choosePresetFile(true, true); };
        copyDiagnostics.onClick = [this] {
            juce::SystemClipboard::copyTextToClipboard(processor.getDiagnosticReport());
            showFileMessage(true, "Diagnostic report copied. Paste it into your bug report; it includes no sound contents or camera session details.");
        };
        for (auto* button : { &renameSound, &exportSound, &importSound, &exportBank, &importBank, &copyDiagnostics }) {
            button->getProperties().set("small", true);
            editor.addChildComponent(*button);
        }
        renameSound.setTooltip("Name the current sound and its selected preset tab.");
        exportSound.setTooltip("Save Single/Blend mode, both tones, Morph, dynamics and signal order to a portable sound file.");
        importSound.setTooltip("Load a portable sound. Your output level and Clean setting stay as they are.");
        exportBank.setTooltip("Save all five preset tabs, including your direct control edits. Use Store first to capture DAW automation or a detached current sound.");
        importBank.setTooltip("Replace all five slots from a bank file. Your current sound keeps playing.");
        copyDiagnostics.setTooltip("Copy version, host, audio settings and companion status for a bug report.");
        for (auto* label : { &soundFileMessage, &bankFileMessage }) {
            label->setColour(juce::Label::textColourId, muted);
            label->setFont(font(12.f));
            label->setJustificationType(juce::Justification::topLeft);
            label->setInterceptsMouseClicks(false, false);
            editor.addChildComponent(*label);
        }
        soundFileMessage.setTitle("Sound file status");
        bankFileMessage.setTitle("Bank file status");
        soundFileMessage.setText("Files keep Single/Blend mode, both tones and signal order. Import replaces the selected tab and keeps Output and Clean.", juce::dontSendNotification);
        bankFileMessage.setText("Import replaces all five slots. Your current sound keeps playing. Export your bank first to keep a copy.", juce::dontSendNotification);

        cameraOpen.setTooltip("Open the local companion for this plug-in instance. Camera permission is requested there only after you choose Enable camera.");
        cameraOpen.onClick = [this] {
            const bool opened = processor.cameraCompanion().open();
            flashStatus(opened ? "Camera companion opened. Enable camera there, or use its number buttons."
                               : "The companion could not open. Check its status on this page.");
            refresh();
        };
        cameraDisconnect.setTooltip("Disconnect this plug-in from the companion. If the browser is no longer responding, turn its camera off there.");
        cameraDisconnect.onClick = [this] {
            processor.cameraCompanion().stop();
            flashStatus("Gesture control disconnected. Check the companion to confirm its camera has stopped.");
            refresh();
        };
        keyboardToggle.setClickingTogglesState(true);
        keyboardToggle.setToggleState(true, juce::dontSendNotification);
        keyboardToggle.setTooltip("Use top-row or numpad 1-5 for slots and 0 for Clean while this editor has focus. Text, slider and menu entry keep their normal keys.");
        keyboardToggle.onClick = [this] {
            heldPerformanceKeys.fill(false);
            keyboardToggle.setButtonText(keyboardToggle.getToggleState() ? "Shortcuts on" : "Shortcuts off");
            refresh();
        };
        keyboardFocus.setTooltip("Focus this plug-in for number-key performance shortcuts. No camera companion is needed.");
        keyboardFocus.onClick = [this] { editor.grabKeyboardFocus(); refresh(); };
        for (auto* button : { &cameraOpen, &cameraDisconnect, &keyboardToggle, &keyboardFocus }) {
            button->getProperties().set("small", true);
            editor.addChildComponent(*button);
        }
        for (auto* label : { &cameraStatus, &cameraMessage, &keyboardHint, &gestureReadout, &lastAction }) {
            label->setColour(juce::Label::textColourId, muted);
            label->setFont(font(12.f));
            label->setJustificationType(juce::Justification::centredLeft);
            label->setInterceptsMouseClicks(false, false);
            editor.addChildComponent(*label);
        }
        cameraStatus.setFont(font(15.f, true));
        cameraStatus.setColour(juce::Label::textColourId, ink);
        gestureReadout.setFont(font(14.f, true));
        gestureReadout.setColour(juce::Label::textColourId, ink);
        cameraStatus.setTitle("Camera connection status");
        cameraMessage.setTitle("Camera permission and tracking status");
        gestureReadout.setTitle("Current hand gesture");
        lastAction.setTitle("Current performance sound");

        for (int i = 0; i < 8; ++i) {
            stages[(std::size_t)i].onClick = [this, i] {
                selectedStage = processor.getStageOrder()[(std::size_t)i];
                switch (selectedStage) {
                    case amp::Stage::Gate: case amp::Stage::Compressor: selectPage(4); break;
                    case amp::Stage::Synth: selectPage(1); break;
                    case amp::Stage::Pitch: selectPage(3); break;
                    default: selectPage(0); break;
                }
                refresh();
            };
            stages[(std::size_t)i].onStagePress = [this, i](const juce::MouseEvent&) {
                // A recall between pointer-down and the threshold must invalidate
                // this press, even if it restores the same name and stage order.
                dragSnapshotRevision = processor.getSnapshotRevision();
                dragOrder = processor.getStageOrder();
                dragSource = i;
                dragBoundary = -1;
                dragEditingSlot = processor.getEditingSlot();
                dragPerformanceSerial = processor.getPerformanceCommandSerial();
                dragPresetName = currentNamedSound();
            };
            stages[(std::size_t)i].onStageDragStart = [this, i](const juce::MouseEvent&) {
                if (dragSource != i || !stageDragIsCurrent()) { cancelStageDrag(); return; }
                selectedStage = dragOrder[(std::size_t)i];
                tooltip.hideTip();
                refresh();
            };
            stages[(std::size_t)i].onStageDragMove = [this](const juce::MouseEvent& event) { updateStageDrag(event); };
            stages[(std::size_t)i].onStageDragEnd = [this](const juce::MouseEvent& event) { finishStageDrag(event); };
            stages[(std::size_t)i].onStagePressEnd = [this] { cancelStageDrag(); };
            editor.addAndMakeVisible(stages[(std::size_t)i]);
        }
        earlier.onClick = [this] { moveSelected(-1); };
        later.onClick = [this] { moveSelected(1); };
        earlier.setTooltip("Move the selected stage one position earlier in both A/B chains.");
        later.setTooltip("Move the selected stage one position later. A gate after reverb can chop its tails.");
        for (auto* button : { &earlier, &later }) {
            button->getProperties().set("small", true);
            editor.addAndMakeVisible(*button);
        }
        status.setColour(juce::Label::textColourId, muted);
        status.setFont(font(11.f));
        status.setJustificationType(juce::Justification::centredLeft);
        editor.addAndMakeVisible(status);
        selectPage(0);
        refresh();
    }

    ~Impl() override {
        for (int side = 0; side < 2; ++side) processor.setPitchMonitorEnabled(side, false);
        editor.removeKeyListener(this);
    }

    void editMorph(float value) {
        setGestureValue(processor.parameters, "morph", value);
        processor.recordEditorParameterEdit(amp::Morph, value);
        refresh();
    }

    void setMode(bool blend) {
        const auto value = blend ? 1.f : 0.f;
        setGestureValue(processor.parameters, "tone.mode", value);
        processor.recordEditorParameterEdit(amp::ToneMode, value);
        flashStatus(blend ? "Blend: customize Tone A and Tone B, then find your mix."
                          : "Single: one effect chain. Your Tone B and blend position stay saved.");
        refresh();
    }

    bool hasPerformanceKeyFocus() const {
        if (!editor.hasKeyboardFocus(true) || editor.isCurrentlyBlockedByAnotherModalComponent()) return false;
        for (auto* target = juce::Component::getCurrentlyFocusedComponent(); target != nullptr; target = target->getParentComponent()) {
            if (dynamic_cast<juce::TextEditor*>(target) != nullptr
                || dynamic_cast<juce::Slider*>(target) != nullptr
                || dynamic_cast<juce::ComboBox*>(target) != nullptr) return false;
            if (target == &editor) return true;
        }
        return false;
    }

    bool keyPressed(const juce::KeyPress& key, juce::Component*) override {
        if (dragSource >= 0 && key.isKeyCode(juce::KeyPress::escapeKey)) {
            cancelStageDrag();
            flashStatus("Effect reorder cancelled.");
            return true;
        }
        if (!keyboardToggle.getToggleState() || key.getModifiers().isAnyModifierKeyDown() || !hasPerformanceKeyFocus()) return false;
        for (int command = 0; command <= 5; ++command) {
            if (!key.isKeyCode('0' + command) && !key.isKeyCode(performanceNumpadKeys()[(std::size_t)command])) continue;
            if (heldPerformanceKeys[(std::size_t)command]) return true;
            if (!processor.applyPerformanceControl(command)) return false;
            heldPerformanceKeys[(std::size_t)command] = true;
            syncPerformanceCommand();
            refresh();
            return true;
        }
        return false;
    }

    bool keyStateChanged(bool isKeyDown, juce::Component*) override {
        if (!isKeyDown) {
            for (std::size_t i = 0; i < heldPerformanceKeys.size(); ++i)
                if (!juce::KeyPress::isKeyCurrentlyDown('0' + (int)i)
                    && !juce::KeyPress::isKeyCurrentlyDown(performanceNumpadKeys()[i])) heldPerformanceKeys[i] = false;
        }
        return false;
    }

    void syncPerformanceCommand() {
        const auto serial = processor.getPerformanceCommandSerial();
        if (serial == lastPerformanceSerial) return;
        lastPerformanceSerial = serial;
        if (storing) setStoring(false);
        const auto slot = processor.getSelectedSlot();
        if (processor.parameters.getRawParameterValue("effects.bypass")->load() > 0.5f)
            flashStatus("Clean guitar: effects off.");
        else if (slot >= 0)
            flashStatus("Slot " + juce::String(slot + 1) + ": " + processor.getSlotName(slot));
    }

    void flashStatus(juce::String message) {
        transientStatus = std::move(message);
        statusTicks = 160;
        status.setText(transientStatus, juce::dontSendNotification);
    }

    void setStoring(bool value) {
        storing = value;
        storeButton.setButtonText(storing ? "Cancel" : "Store");
        storeButton.setToggleState(storing, juce::dontSendNotification);
        for (auto& slot : slots) slot->setStoring(storing);
        if (storing) flashStatus("Choose a slot to store the current A/B sound, morph position, dynamics, and stage order.");
        else statusTicks = 0;
    }

    bool moveStageTo(int from, int to, bool checkDragContext = false) {
        const auto order = checkDragContext ? dragOrder : processor.getStageOrder();
        if (from < 0 || from >= (int)order.size() || to < 0 || to >= (int)order.size() || from == to) return false;
        const juce::Component::SafePointer<AmpAudioProcessorEditor> safeEditor(&editor);
        bool moved = true;
        if (checkDragContext) moved = processor.tryMoveStage(from, to, dragSnapshotRevision, order);
        else processor.moveStage(from, to);
        if (safeEditor == nullptr) return true;
        if (!moved) return false;
        selectedStage = order[(std::size_t)from];
        flashStatus(juce::String(amp::stageName(selectedStage)) + " moved to position " + juce::String(to + 1) + ".");
        refresh();
        return true;
    }

    void moveSelected(int direction) {
        cancelStageDrag();
        const auto order = processor.getStageOrder();
        const auto it = std::find(order.begin(), order.end(), selectedStage);
        if (it != order.end()) {
            const auto from = (int)std::distance(order.begin(), it);
            moveStageTo(from, from + direction);
        }
    }

    void cancelStageDrag() {
        const bool wasDragging = dragSource >= 0;
        dragSource = dragBoundary = -1;
        for (auto& stage : stages) stage.cancelDrag();
        if (wasDragging) editor.repaint(chainBounds.expanded(8, 0));
    }

    bool stageDragIsCurrent() const {
        return dragSource >= 0 && (dragSnapshotRevision & 1u) == 0u
            && processor.getStageOrder() == dragOrder
            && processor.getEditingSlot() == dragEditingSlot
            && processor.getPerformanceCommandSerial() == dragPerformanceSerial
            && currentNamedSound() == dragPresetName
            && processor.getSnapshotRevision() == dragSnapshotRevision;
    }

    juce::String currentNamedSound() const {
        const auto name = processor.getPresetName();
        return name.endsWith(" *") ? name.dropLastCharacters(2) : name;
    }

    void updateStageDrag(const juce::MouseEvent& event) {
        if (dragSource < 0) return;
        if (!stageDragIsCurrent()) { cancelStageDrag(); return; }
        const auto position = event.getEventRelativeTo(&editor).position;
        const auto strip = stages.front().getBounds().getUnion(stages.back().getBounds());
        int boundary = -1;
        if (strip.expanded(10, 10).toFloat().contains(position)) {
            boundary = (int)stages.size();
            for (int i = 0; i < (int)stages.size(); ++i)
                if (position.x < (float)stages[(std::size_t)i].getBounds().getCentreX()) { boundary = i; break; }
        }
        if (dragBoundary != boundary) {
            dragBoundary = boundary;
            editor.repaint(chainBounds.expanded(8, 0));
        }
    }

    void finishStageDrag(const juce::MouseEvent& event) {
        updateStageDrag(event);
        const auto from = dragSource;
        const auto to = dragBoundary < 0 ? -1 : dragBoundary - (dragBoundary > from ? 1 : 0);
        cancelStageDrag();
        if (!moveStageTo(from, to, true)) refresh();
    }

    void setFileButtonsEnabled(bool enabled) {
        for (auto* button : { &exportSound, &importSound, &exportBank, &importBank }) button->setEnabled(enabled);
    }

    void showFileMessage(bool bank, const juce::String& message) {
        (bank ? bankFileMessage : soundFileMessage).setText(message, juce::dontSendNotification);
        flashStatus(message);
    }

    void choosePresetFile(bool importing, bool bank) {
        if (fileDialogOpen) return;
        const auto requestedName = (bank ? bankFileName : soundFileName).getText();
        juce::String content, error;
        if (!importing) {
            content = processor.exportPresetFile(requestedName, bank, error);
            if (content.isEmpty()) { showFileMessage(bank, error); return; }
        }
        const juce::String suffix = bank ? ".amp-bank.json" : ".amp-preset.json";
        const auto filename = juce::File::createLegalFileName(requestedName.trim().isEmpty() ? "Amp Playground" : requestedName.trim()) + suffix;
        const auto initial = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile(filename);
        fileChooser = std::make_unique<juce::FileChooser>(
            juce::String(importing ? "Import " : "Export ") + (bank ? "five-slot bank" : "sound"), initial, "*.json");
        fileDialogOpen = true;
        setFileButtonsEnabled(false);
        const juce::Component::SafePointer<AmpAudioProcessorEditor> safeEditor(&editor);
        const int flags = importing
            ? juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
            : juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting;
        fileChooser->launchAsync(flags, [safeEditor, importing, bank, content](const juce::FileChooser& chooser) {
            if (safeEditor == nullptr || safeEditor->impl == nullptr) return;
            auto& self = *safeEditor->impl;
            self.fileDialogOpen = false;
            self.setFileButtonsEnabled(true);
            const auto file = chooser.getResult();
            if (file == juce::File()) return;
            if (importing) {
                const auto size = file.getSize();
                if (size <= 0 || size > static_cast<juce::int64>(amp::presetfile::maxFileBytes)) {
                    self.showFileMessage(bank, "Choose a nonempty preset or bank file no larger than 128 KiB.");
                    return;
                }
                juce::FileInputStream stream(file);
                juce::MemoryBlock bytes(amp::presetfile::maxFileBytes + 1);
                const int read = stream.openedOk() ? stream.read(bytes.getData(), static_cast<int>(bytes.getSize())) : -1;
                if (read <= 0 || read > static_cast<int>(amp::presetfile::maxFileBytes) || !stream.isExhausted()
                    || std::memchr(bytes.getData(), 0, static_cast<std::size_t>(juce::jmax(0, read))) != nullptr
                    || !juce::CharPointer_UTF8::isValidString(static_cast<const char*>(bytes.getData()), read)) {
                    self.showFileMessage(bank, "This file could not be read as UTF-8 JSON.");
                    return;
                }
                const auto json = juce::String::fromUTF8(static_cast<const char*>(bytes.getData()), read);
                juce::String message;
                if (self.processor.importPresetFile(json, bank, message)) {
                    self.setStoring(false);
                    self.lastPerformanceSerial = self.processor.getPerformanceCommandSerial();
                    if (bank) {
                        self.autoBankName = self.processor.getBankName();
                        self.bankFileName.setText(self.autoBankName, false);
                    } else {
                        self.autoSoundName = self.processor.getPresetName();
                        self.soundFileName.setText(self.autoSoundName, false);
                    }
                }
                self.showFileMessage(bank, message);
                self.refresh();
            } else {
                juce::TemporaryFile temporary(file);
                if (!temporary.getFile().replaceWithText(content) || !temporary.overwriteTargetFileWithTemporary()) {
                    self.showFileMessage(bank, "The file could not be saved. Choose a writable folder and try again.");
                    return;
                }
                self.showFileMessage(bank, "Exported " + file.getFileName() + ".");
            }
        });
    }

    void selectPage(int nextPage) {
        page = juce::jlimit(0, (int)pages.size() - 1, nextPage);
        for (auto* component : std::initializer_list<juce::Component*> { &morph, &morphReadout, &auditionA, &auditionB })
            component->setVisible(!singleMode && page < 5);
        for (int i = 0; i < (int)pages.size(); ++i) pages[(std::size_t)i].setToggleState(i == page, juce::dontSendNotification);
        for (auto* component : std::initializer_list<juce::Component*> { &cameraOpen, &cameraDisconnect, &keyboardToggle, &keyboardFocus,
                                                                      &cameraStatus, &cameraMessage, &keyboardHint, &gestureReadout, &lastAction })
            component->setVisible(page == 5);
        for (auto* component : std::initializer_list<juce::Component*> { &soundFileName, &bankFileName, &renameSound, &exportSound,
                                                                      &importSound, &exportBank, &importBank, &copyDiagnostics,
                                                                      &soundFileMessage, &bankFileMessage })
            component->setVisible(page == 6);
        for (auto& control : controls) if (control) control->setVisible(false);
        visibleLeft.clear(); visibleRight.clear();
        auto addSides = [this](std::initializer_list<amp::SideParameter> list) {
            for (auto parameter : list) {
                visibleLeft.push_back(amp::sideIndex(0, parameter));
                visibleRight.push_back(amp::sideIndex(1, parameter));
            }
        };
        if (page == 0) addSides({ amp::Drive, amp::ToneCutoff, amp::DelayMix, amp::ReverbMix,
                                  amp::DelayTime, amp::DelayFeedback, amp::DelaySync, amp::DelayDivision });
        else if (page == 1) addSides({ amp::SynthEnabled, amp::SynthMix, amp::SynthOscMix, amp::SynthDetune,
                                       amp::SynthWave, amp::SynthOctave, amp::SynthWave2, amp::SynthOctave2 });
        else if (page == 2) addSides({ amp::SynthCutoff, amp::SynthResonance, amp::SynthAttack, amp::SynthRelease, amp::SynthGlide });
        else if (page == 3) {
            for (int side = 0; side < 2; ++side) {
                auto& visible = side == 0 ? visibleLeft : visibleRight;
                if (showingCorrection[(std::size_t)side])
                    visible = { amp::correctionIndex(side, amp::CorrectionEnabled), amp::correctionIndex(side, amp::CorrectionAmount),
                                amp::correctionIndex(side, amp::CorrectionSpeed), amp::sideIndex(side, amp::PitchMix) };
                else
                    visible = { amp::sideIndex(side, amp::PitchEnabled), amp::sideIndex(side, amp::PitchSemitones),
                                amp::sideIndex(side, amp::PitchCents), amp::sideIndex(side, amp::PitchMix) };
            }
        }
        else if (page == 4) {
            visibleLeft = { amp::GateEnabled, amp::GateThreshold, amp::GateAttack, amp::GateHold, amp::GateRelease };
            visibleRight = { amp::CompressorEnabled, amp::CompressorThreshold, amp::CompressorRatio,
                             amp::CompressorAttack, amp::CompressorRelease, amp::CompressorMakeup };
        }
        if (singleMode && page <= 3) visibleRight.clear();
        for (int side = 0; side < 2; ++side) {
            const auto s = (std::size_t)side;
            const bool visible = page == 3 && (side == 0 || !singleMode);
            noteKeyboards[s]->setVisible(visible && showingCorrection[s]);
            correctionViews[s].setVisible(visible);
            transposeViews[s].setVisible(visible);
            correctionViews[s].setToggleState(showingCorrection[s], juce::dontSendNotification);
            transposeViews[s].setToggleState(!showingCorrection[s], juce::dontSendNotification);
        }
        for (auto index : visibleLeft) {
            controls[index]->setVisible(true);
            controls[index]->setEnabled(page != 3 || processor.isStudio());
        }
        for (auto index : visibleRight) {
            controls[index]->setVisible(true);
            controls[index]->setEnabled(page != 3 || processor.isStudio());
        }
        layout();
        refreshPitchMonitoring();
        editor.repaint();
    }

    void refreshPitchMonitoring() {
        const auto now = juce::Time::getMillisecondCounterHiRes();
        const auto serial = processor.getPitchReadingSerial();
        const bool comparingClean = processor.parameters.getRawParameterValue("effects.bypass")->load() > 0.5f;
        if (serial != lastPitchReadingSerial) {
            lastPitchReadingSerial = serial;
            lastPitchReadingTime = now;
        }
        for (int side = 0; side < 2; ++side) {
            const auto s = (std::size_t)side;
            const bool enabled = processor.isStudio() && !comparingClean && noteKeyboards[s]->isShowing();
            if (enabled != pitchMonitorEnabled[s]) {
                pitchMonitorEnabled[s] = enabled;
                pitchMonitorStartSerial[s] = serial;
                processor.setPitchMonitorEnabled(side, enabled);
            }
            // A closed editor/panel never turns analysis on. Reopening waits
            // for a new audio publication, and stopped callbacks cannot leave
            // an apparently live note lit indefinitely.
            const bool fresh = enabled && serial != pitchMonitorStartSerial[s]
                && now - lastPitchReadingTime < 250.0;
            noteKeyboards[s]->setPitchReading(fresh ? processor.getPitchReading(side) : amp::PitchReading {},
                                            comparingClean ? "Clean comparison" : "");
        }
    }

    void layoutControls(const std::vector<std::size_t>& indices, juce::Rectangle<int> panelArea, int side) {
        if (indices.empty()) return;
        auto area = panelArea.reduced(10, 0);
        area.removeFromTop(page == 3 && showingCorrection[(std::size_t)side] ? 43 : 49);
        if (page == 3 && showingCorrection[(std::size_t)side]) {
            // Studio uses the previous helper-line space for its live readout;
            // the minimum key and knob sizes remain the same in both products.
            area.removeFromBottom(processor.isStudio() ? 2 : 20);
            const int controlHeight = juce::jlimit(94, 120, area.getHeight() - (processor.isStudio() ? 122 : 104));
            auto controlRow = area.removeFromTop(controlHeight);
            const int width = controlRow.getWidth() / 4;
            for (auto index : indices) controls[index]->setBounds(controlRow.removeFromLeft(width));
            area.removeFromTop(4);
            const int keyboardWidth = juce::jmin(520, area.getWidth() - 10);
            noteKeyboards[(std::size_t)side]->setBounds(area.withSizeKeepingCentre(keyboardWidth, area.getHeight()));
            return;
        }
        area.removeFromBottom(page == 3 && !processor.isStudio() ? 62 : 20);
        const int columns = singleMode && page <= 3 ? (indices.size() >= 7 ? 4 : (int)indices.size())
            : indices.size() >= 7 ? 4 : indices.size() >= 5 ? 3 : 4;
        const int rows = ((int)indices.size() + columns - 1) / columns;
        const int width = area.getWidth() / columns;
        const int height = juce::jmin(128, area.getHeight() / juce::jmax(1, rows));
        const int offset = rows == 1 ? juce::jmax(0, (area.getHeight() - height) / 2 - 4) : 0;
        for (std::size_t i = 0; i < indices.size(); ++i) {
            controls[indices[i]]->setBounds(area.getX() + (int)(i % columns) * width,
                                            area.getY() + offset + (int)(i / columns) * height, width, height);
        }
    }

    void layout() {
        cancelStageDrag(); // A resize or mode/page change invalidates the old pointer geometry.
        auto bounds = editor.getLocalBounds().reduced(22, 0);
        const bool compact = editor.getHeight() < 720;
        headerBounds = bounds.removeFromTop(compact ? 70 : 78);
        bankBounds = bounds.removeFromTop(compact ? 54 : 60);
        modeBounds = bounds.removeFromTop(compact ? 57 : 64);
        morphBounds = singleMode || page >= 5 ? juce::Rectangle<int>() : bounds.removeFromTop(compact ? 76 : 86).reduced(0, 3);
        bounds.removeFromTop(compact ? 7 : 10);
        pageBounds = bounds.removeFromTop(compact ? 30 : 34);
        bounds.removeFromTop(compact ? 7 : 10);
        footerBounds = bounds.removeFromBottom(compact ? 28 : 32);
        chainBounds = bounds.removeFromBottom(compact ? 80 : 93);
        bounds.removeFromBottom(8);
        auto panels = bounds;
        leftPanel = panels.removeFromLeft((panels.getWidth() - 14) / 2);
        panels.removeFromLeft(14);
        rightPanel = panels;
        if (singleMode && page <= 3) {
            leftPanel = bounds;
            rightPanel = {};
        }

        auto headerRight = headerBounds.withTrimmedTop(15).withTrimmedBottom(12);
        auto out = headerRight.removeFromRight(157);
        outputLabel.setBounds(out.removeFromTop(16));
        output.setBounds(out);
        headerRight.removeFromRight(18);
        meter.setBounds(headerRight.removeFromRight(138).withHeight(32).withY(headerBounds.getY() + 28));

        auto bank = bankBounds.reduced(0, 7);
        const int slotWidth = (bank.getWidth() - 8 * 4) / 5;
        for (auto& slot : slots) { slot->setBounds(bank.removeFromLeft(slotWidth)); bank.removeFromLeft(8); }

        auto mode = modeBounds.reduced(0, 8);
        const int headingWidth = juce::jlimit(203, 290, editor.getWidth() / 4);
        auto context = mode.removeFromLeft(headingWidth);
        presetHeading.setBounds(context.removeFromTop(23));
        presetHint.setBounds(context);
        mode.removeFromLeft(10);
        singleButton.setBounds(mode.removeFromLeft(76).withHeight(32));
        mode.removeFromLeft(4);
        blendButton.setBounds(mode.removeFromLeft(76).withHeight(32));
        storeButton.setBounds(mode.removeFromRight(62).withHeight(32));
        mode.removeFromRight(8);
        mode.removeFromLeft(17);
        library.setBounds(mode.withHeight(32));

        auto morphArea = morphBounds.reduced(20, 5);
        morphArea.removeFromTop(22);
        auto middle = morphArea.removeFromTop(42);
        auditionA.setBounds(middle.removeFromLeft(65).withHeight(28).withY(middle.getY() + 6));
        auditionB.setBounds(middle.removeFromRight(65).withHeight(28).withY(middle.getY() + 6));
        middle.reduce(18, 0);
        morph.setBounds(middle);
        clean.setBounds(headerBounds.getRight() - 447, headerBounds.getY() + 26, 104, 28);
        morphReadout.setBounds(morphBounds.getRight() - 180, morphBounds.getY() + 7, 159, 20);

        auto tabArea = pageBounds;
        const int tabWidth = juce::jmin(153, (tabArea.getWidth() - 8 * ((int)pages.size() - 1)) / (int)pages.size());
        for (auto& tab : pages) { tab.setBounds(tabArea.removeFromLeft(tabWidth)); tabArea.removeFromLeft(8); }
        layoutControls(visibleLeft, leftPanel, 0);
        layoutControls(visibleRight, rightPanel, 1);
        for (int side = 0; side < 2; ++side) {
            auto header = (side == 0 ? leftPanel : rightPanel).reduced(14, 0);
            header.setY(header.getY() + 13);
            header.setHeight(25);
            transposeViews[(std::size_t)side].setBounds(header.removeFromRight(79));
            header.removeFromRight(4);
            correctionViews[(std::size_t)side].setBounds(header.removeFromRight(79));
        }

        auto cameraLeft = leftPanel.reduced(17, 0);
        cameraStatus.setBounds(cameraLeft.withY(leftPanel.getY() + 45).withHeight(24));
        cameraMessage.setBounds(cameraLeft.withY(leftPanel.getY() + 71).withHeight(42));
        auto cameraButtons = cameraLeft.withY(leftPanel.getY() + 121).withHeight(32);
        cameraDisconnect.setBounds(cameraButtons.removeFromRight(96));
        cameraButtons.removeFromRight(9);
        cameraOpen.setBounds(cameraButtons);
        auto cameraRight = rightPanel.reduced(17, 0);
        keyboardToggle.setBounds(cameraRight.getRight() - 108, rightPanel.getY() + 45, 108, 28);
        keyboardFocus.setBounds(cameraRight.getX(), rightPanel.getY() + 83, 112, 30);
        keyboardHint.setBounds(cameraRight.getX() + 121, rightPanel.getY() + 78, cameraRight.getWidth() - 121, 40);
        gestureReadout.setBounds(cameraRight.getX() + 67, rightPanel.getY() + 144, cameraRight.getWidth() - 76, 48);
        lastAction.setBounds(cameraRight.withY(rightPanel.getY() + 218).withHeight(30));

        auto soundArea = leftPanel.reduced(17, 0);
        soundFileName.setBounds(soundArea.withY(leftPanel.getY() + 49).withHeight(31));
        renameSound.setBounds(soundArea.getX(), leftPanel.getY() + 89, 130, 30);
        auto soundButtons = soundArea.withY(leftPanel.getY() + 129).withHeight(32);
        exportSound.setBounds(soundButtons.removeFromLeft((soundButtons.getWidth() - 9) / 2));
        soundButtons.removeFromLeft(9);
        importSound.setBounds(soundButtons);
        soundFileMessage.setBounds(soundArea.withY(leftPanel.getY() + 177).withHeight(leftPanel.getHeight() - 192));
        auto bankArea = rightPanel.reduced(17, 0);
        bankFileName.setBounds(bankArea.withY(rightPanel.getY() + 49).withHeight(31));
        auto bankButtons = bankArea.withY(rightPanel.getY() + 89).withHeight(32);
        exportBank.setBounds(bankButtons.removeFromLeft((bankButtons.getWidth() - 9) / 2));
        bankButtons.removeFromLeft(9);
        importBank.setBounds(bankButtons);
        copyDiagnostics.setBounds(bankArea.getX(), rightPanel.getY() + 129, 184, 32);
        bankFileMessage.setBounds(bankArea.withY(rightPanel.getY() + 177).withHeight(rightPanel.getHeight() - 192));

        auto chain = chainBounds.reduced(0, 5);
        auto heading = chain.removeFromTop(24);
        later.setBounds(heading.removeFromRight(66));
        heading.removeFromRight(5);
        earlier.setBounds(heading.removeFromRight(66));
        chain.removeFromTop(8);
        auto strip = chain.removeFromTop(35);
        const int stageWidth = (strip.getWidth() - 7 * 7) / 8;
        for (auto& stage : stages) { stage.setBounds(strip.removeFromLeft(stageWidth)); strip.removeFromLeft(7); }
        status.setBounds(footerBounds);
    }

    void refresh() {
        syncPerformanceCommand();
        const bool nextSingle = processor.parameters.getRawParameterValue("tone.mode")->load() < 0.5f;
        if (nextSingle != singleMode) {
            singleMode = nextSingle;
            selectPage(page);
        }
        refreshPitchMonitoring();
        singleButton.setToggleState(singleMode, juce::dontSendNotification);
        blendButton.setToggleState(!singleMode, juce::dontSendNotification);
        const auto editingSlot = processor.getEditingSlot();
        presetHeading.setText(editingSlot >= 0 ? juce::String(editingSlot + 1) + "  " + processor.getSlotName(editingSlot)
                                              : "Current sound", juce::dontSendNotification);
        presetHint.setText(editingSlot >= 0 ? "Control edits stay in this preset tab."
                                           : "Choose a tab, or Store this sound.", juce::dontSendNotification);
        if (!hasPerformanceKeyFocus()) heldPerformanceKeys.fill(false);
        cameraState = processor.cameraCompanion().getState();
        cameraDisconnect.setEnabled(cameraState.enabled);
        cameraOpen.setButtonText(cameraState.enabled ? "Reopen companion" : "Open camera companion");
        const juce::String connection = !cameraState.enabled ? "Camera gestures are off"
            : cameraState.connected ? "Companion connected" : "Waiting for the companion";
        cameraStatus.setText(connection, juce::dontSendNotification);
        cameraMessage.setText(cameraState.message.isNotEmpty() ? cameraState.message
            : "Open the companion, then choose Enable camera there.", juce::dontSendNotification);
        keyboardHint.setText(!keyboardToggle.getToggleState() ? "Number-key shortcuts are paused."
            : hasPerformanceKeyFocus() ? "Ready: top-row or numpad 1-5 and 0."
                                      : "Click Focus for keys. Finish any number or menu entry first.", juce::dontSendNotification);
        const bool handCandidate = cameraState.connected && cameraState.candidate >= 0 && cameraState.candidate <= 5;
        const auto candidate = cameraState.candidate;
        gestureReadout.setText(handCandidate ? (candidate == 0 ? "Closed fist\nClean guitar"
                : "Slot " + juce::String(candidate) + "\n" + processor.getSlotName(candidate - 1))
            : cameraState.cameraState == "ready" || cameraState.cameraState == "tracking"
                ? "Show your whole hand\nHold a pose steady."
                : "Camera preview stays\nin the companion.", juce::dontSendNotification);
        const auto currentSlot = processor.getSelectedSlot();
        lastAction.setText(clean.getToggleState() ? "NOW  Clean guitar / effects off"
            : currentSlot >= 0 ? "NOW  " + juce::String(currentSlot + 1) + "  " + processor.getSlotName(currentSlot)
                               : "NOW  " + processor.getPresetName(), juce::dontSendNotification);
        if (page == 5) editor.repaint(leftPanel.getUnion(rightPanel));
        const auto blend = juce::roundToInt(morph.getValue() * 100.0);
        morphReadout.setText(juce::String(100 - blend) + "% A  /  " + juce::String(blend) + "% B", juce::dontSendNotification);
        meter.setLevels(processor.getInputPeak(), processor.getOutputPeak());
        shownOrder = processor.getStageOrder();
        if (dragSource >= 0 && !stageDragIsCurrent()) cancelStageDrag();
        int selectedIndex = 0;
        constexpr const char* stageLabels[] { "Gate", "Compressor", "Synth", "Pitch", "Drive", "Tone", "Delay", "Reverb" };
        for (std::size_t i = 0; i < stages.size(); ++i) {
            stages[i].setButtonText(juce::String((int)i + 1) + "  " + stageLabels[(std::size_t)shownOrder[i]]);
            stages[i].setTitle("Signal stage " + juce::String(stageLabels[(std::size_t)shownOrder[i]]));
            stages[i].setToggleState(shownOrder[i] == selectedStage, juce::dontSendNotification);
            stages[i].setTooltip(juce::String(amp::stageName(shownOrder[i])) + ": drag to reorder, or click to select and use Earlier / Later. Escape cancels a drag.");
            if (shownOrder[i] == selectedStage) selectedIndex = (int)i;
        }
        earlier.setEnabled(selectedIndex > 0);
        later.setEnabled(selectedIndex < 7);
        for (int i = 0; i < 5; ++i) {
            slots[(std::size_t)i]->setToggleState(i == editingSlot, juce::dontSendNotification);
            slots[(std::size_t)i]->setSlotName(processor.getSlotName(i));
        }
        const auto presetName = processor.getPresetName();
        const auto fileName = presetName.endsWith(" *") ? presetName.dropLastCharacters(2) : presetName;
        if (!soundFileName.hasKeyboardFocus(true) && soundFileName.getText() == autoSoundName)
            soundFileName.setText(fileName, false);
        autoSoundName = fileName;
        const auto currentBankName = processor.getBankName();
        if (!bankFileName.hasKeyboardFocus(true) && bankFileName.getText() == autoBankName)
            bankFileName.setText(currentBankName, false);
        autoBankName = currentBankName;
        if (!library.isPopupActive() && !library.hasKeyboardFocus(true)) {
            if (library.getText() != presetName) library.setText(presetName, juce::dontSendNotification);
        }
        if (statusTicks > 0) --statusTicks;
        if (statusTicks == 0 && !storing) {
            const auto frequency = juce::jmax(processor.getTrackedFrequency(0), processor.getTrackedFrequency(1));
            const juce::String tracked = frequency > 0.f ? "  |  Tracking " + juce::String(frequency, 1) + " Hz" : "";
            status.setText("Native audio  |  " + juce::String(processor.getLatencySamples())
                               + " samples added  |  Monophonic synth" + tracked, juce::dontSendNotification);
        }
    }

    void paintPanel(juce::Graphics& g, juce::Rectangle<int> area, bool isB) {
        g.setColour(panel);
        g.fillRoundedRectangle(area.toFloat(), 12.f);
        g.setColour(line);
        g.drawRoundedRectangle(area.toFloat().reduced(0.5f), 12.f, 1.f);
        const auto titleArea = area.withTrimmedLeft(17).withTrimmedTop(13).withHeight(24);
        auto badge = juce::Rectangle<float>((float)titleArea.getX(), (float)titleArea.getY(), 25.f, 25.f);
        g.setColour(isB ? paleOrange : sage);
        g.fillRoundedRectangle(badge, 6.f);
        g.setColour(isB ? orange.darker(0.12f) : ink);
        g.setFont(font(12.f, true));
        g.drawText(page == 4 ? (isB ? "C" : "G") : singleMode ? "1" : (isB ? "B" : "A"), badge, juce::Justification::centred);
        g.setFont(font(15.f, true));
        g.setColour(ink);
        const juce::String title = page == 4 ? (isB ? "Compressor" : "Noise gate")
            : singleMode ? "Your sound" : (isB ? "Tone B" : "Tone A");
        g.drawText(title, titleArea.withTrimmedLeft(35), juce::Justification::centredLeft);
        g.setColour(muted);
        g.setFont(font(10.5f));
        const juce::String tag = page == 4 ? "SHARED SETTINGS" : singleMode ? "SINGLE EFFECT CHAIN" : "INDEPENDENT CHAIN";
        if (page != 3) g.drawText(tag, titleArea.withTrimmedRight(2), juce::Justification::centredRight);
        const bool correction = page == 3 && showingCorrection[isB ? 1 : 0];
        if (correction && processor.isStudio()) return;
        if (page == 3 && !correction && !processor.isStudio()) {
            g.setColour(paleOrange.withAlpha(0.55f));
            auto note = area.reduced(15, 12).removeFromBottom(50);
            g.fillRoundedRectangle(note.toFloat(), 6.f);
            g.setColour(orange.darker(0.3f));
            g.setFont(font(11.5f));
            g.drawFittedText("Original-audio transposition is available in Studio.\nSynth oscillator octaves remain available here.",
                             note.reduced(10, 5), juce::Justification::centredLeft, 2, 1.f);
        } else {
            juce::String note;
            if (page == 1) note = "Two oscillators follow the same guitar note.";
            else if (page == 2) note = "Tracking and envelope response vary with the note.";
            else if (correction) note = "Correction plays in Studio; note choices are saved here.";
            else if (page == 3) note = "Transpose the guitar audio, including chords.";
            else if (page == 4) note = singleMode ? "Applied to your single effect chain." : "Independent detector state in each A/B chain.";
            else note = "Tempo sync follows your DAW; manual time is the fallback.";
            g.setColour(muted);
            g.setFont(font(10.5f));
            g.drawFittedText(note, area.reduced(17, 0).removeFromBottom(20), juce::Justification::centredLeft, 1);
        }
    }

    void paintCameraPanel(juce::Graphics& g, juce::Rectangle<int> area, bool keyboard) {
        g.setColour(panel);
        g.fillRoundedRectangle(area.toFloat(), 12.f);
        g.setColour(line);
        g.drawRoundedRectangle(area.toFloat().reduced(0.5f), 12.f, 1.f);
        const auto content = area.reduced(17, 0);
        g.setColour(ink);
        g.setFont(font(15.f, true));
        g.drawText(keyboard ? "Keys + gestures" : "Camera companion", content.withY(area.getY() + 13).withHeight(25),
                   juce::Justification::centredLeft);
        if (!keyboard) {
            g.setColour(muted);
            g.setFont(font(11.5f));
            g.drawFittedText("Camera permission is requested in your browser. Hand tracking stays on this computer. Video is not recorded or uploaded; only gestures reach this plug-in.",
                             content.withY(area.getY() + 165).withHeight(66), juce::Justification::topLeft, 4, 1.f);
            g.setFont(font(11.f));
            g.drawFittedText("Keep the companion visible while tracking.\nAudio stays in your DAW.",
                             content.withY(area.getBottom() - 46).withHeight(31), juce::Justification::topLeft, 2, 1.f);
            return;
        }
        g.setColour(ink);
        g.setFont(font(12.f, true));
        g.drawText("Number-key shortcuts", content.withY(area.getY() + 46).withHeight(26).withTrimmedRight(116),
                   juce::Justification::centredLeft);
        const auto readout = content.withY(area.getY() + 132).withHeight(78);
        g.setColour(sage);
        g.fillRoundedRectangle(readout.toFloat(), 8.f);
        const auto number = juce::Rectangle<float>((float)readout.getX() + 10.f, (float)readout.getY() + 10.f, 45.f, 45.f);
        const bool candidate = cameraState.connected && cameraState.candidate >= 0 && cameraState.candidate <= 5;
        g.setColour(candidate ? paleOrange : line);
        g.fillRoundedRectangle(number, 7.f);
        g.setColour(candidate ? orange.darker(0.1f) : muted);
        g.setFont(font(24.f, true));
        g.drawText(candidate ? juce::String(cameraState.candidate) : "-", number, juce::Justification::centred);
        const auto rail = readout.reduced(10, 0).withY(readout.getBottom() - 10).withHeight(4).toFloat();
        g.setColour(line);
        g.fillRoundedRectangle(rail, 2.f);
        if (candidate) {
            g.setColour(orange);
            g.fillRoundedRectangle(rail.withWidth(rail.getWidth() * juce::jlimit(0.f, 1.f, cameraState.progress)), 2.f);
        }
        g.setColour(muted);
        g.setFont(font(11.f));
        g.drawFittedText("1-5 recall slots. 0 or a closed fist turns effects off.\nChanges apply immediately after recognition.",
                         content.withY(area.getBottom() - 38).withHeight(30), juce::Justification::topLeft, 2, 1.f);
    }

    void paintPresetPanel(juce::Graphics& g, juce::Rectangle<int> area, bool bank) {
        g.setColour(panel);
        g.fillRoundedRectangle(area.toFloat(), 12.f);
        g.setColour(line);
        g.drawRoundedRectangle(area.toFloat().reduced(0.5f), 12.f, 1.f);
        g.setColour(ink);
        g.setFont(font(15.f, true));
        g.drawText(bank ? "Five-slot bank" : "Current sound", area.reduced(17, 0).withY(area.getY() + 13).withHeight(25),
                   juce::Justification::centredLeft);
    }

    void paint(juce::Graphics& g) {
        g.fillAll(paper);
        drawBrand(g, juce::Rectangle<float>(24.f, 23.f, 39.f, 39.f));
        g.setColour(ink);
        g.setFont(font(25.f, true));
        g.drawText("Amp playground", 76, 18, 230, 32, juce::Justification::centredLeft);
        g.setColour(muted);
        g.setFont(font(9.5f, true));
        g.drawText("ENORMOUS BRAIN / QUAD / 0.1.0-alpha.8", 78, 51, 245, 17, juce::Justification::centredLeft);
        const auto badge = juce::Rectangle<float>(317.f, 28.f, processor.isStudio() ? 66.f : 53.f, 24.f);
        g.setColour(processor.isStudio() ? sage : paleOrange);
        g.fillRoundedRectangle(badge, 12.f);
        g.setColour(processor.isStudio() ? ink : orange.darker(0.2f));
        g.setFont(font(10.5f, true));
        g.drawText(processor.isStudio() ? "STUDIO" : "LIVE", badge, juce::Justification::centred);
        g.setColour(line);
        g.drawHorizontalLine(headerBounds.getBottom() - 1, 22.f, (float)editor.getWidth() - 22.f);

        if (!singleMode && page < 5) {
            g.setColour(dark);
            g.fillRoundedRectangle(morphBounds.toFloat(), 12.f);
            g.setColour(paper);
            g.setFont(font(13.f, true));
            g.drawText("Find your blend.", morphBounds.getX() + 20, morphBounds.getY() + 7, 260, 22, juce::Justification::centredLeft);
        }

        if (page == 5) {
            paintCameraPanel(g, leftPanel, false);
            paintCameraPanel(g, rightPanel, true);
        } else if (page == 6) {
            paintPresetPanel(g, leftPanel, false);
            paintPresetPanel(g, rightPanel, true);
        } else {
            paintPanel(g, leftPanel, false);
            if (!singleMode || page == 4) paintPanel(g, rightPanel, true);
        }
        g.setColour(ink);
        g.setFont(font(12.f, true));
        g.drawText("Signal order", chainBounds.getX(), chainBounds.getY() + 7, 100, 20, juce::Justification::centredLeft);
        g.setFont(font(10.5f));
        g.setColour(muted);
        g.drawText(singleMode ? "Drag a stage, or select it and use Earlier / Later." : "Drag a stage, or use Earlier / Later. A + B share the order.",
                    chainBounds.getX() + 108, chainBounds.getY() + 7, chainBounds.getWidth() - 270, 20, juce::Justification::centredLeft);
        const auto dragTarget = dragBoundary - (dragBoundary > dragSource ? 1 : 0);
        if (dragSource >= 0 && dragBoundary >= 0 && dragTarget != dragSource) {
            const auto strip = stages.front().getBounds().getUnion(stages.back().getBounds());
            const float x = dragBoundary == 0 ? (float)strip.getX() - 3.5f
                : dragBoundary == (int)stages.size() ? (float)strip.getRight() + 3.5f
                : (float)(stages[(std::size_t)dragBoundary - 1].getRight() + stages[(std::size_t)dragBoundary].getX()) * 0.5f;
            g.setColour(orange);
            g.fillRoundedRectangle(x - 1.5f, (float)strip.getY() - 3.f, 3.f, (float)strip.getHeight() + 6.f, 1.5f);
            g.fillEllipse(x - 3.f, (float)strip.getY() - 5.f, 6.f, 6.f);
        }
        g.setColour(line);
        g.drawHorizontalLine(footerBounds.getY(), (float)footerBounds.getX(), (float)footerBounds.getRight());
    }
};

AmpAudioProcessorEditor::AmpAudioProcessorEditor(AmpAudioProcessor& processor)
    : juce::AudioProcessorEditor(processor), impl(std::make_unique<Impl>(*this, processor)) {
    setResizable(true, true);
    setResizeLimits(880, 680, 1600, 1100);
    setSize(1000, 760);
    startTimerHz(20);
}

AmpAudioProcessorEditor::~AmpAudioProcessorEditor() {
    stopTimer();
    setLookAndFeel(nullptr);
    impl.reset();
}

void AmpAudioProcessorEditor::paint(juce::Graphics& g) { impl->paint(g); }
void AmpAudioProcessorEditor::resized() { if (impl) impl->layout(); }
void AmpAudioProcessorEditor::visibilityChanged() { if (impl) impl->refreshPitchMonitoring(); }
void AmpAudioProcessorEditor::timerCallback() { impl->refresh(); }
void AmpAudioProcessorEditor::focusLost(FocusChangeType) {
    if (impl) {
        impl->heldPerformanceKeys.fill(false);
        if (!hasKeyboardFocus(true)) impl->cancelStageDrag();
    }
}
void AmpAudioProcessorEditor::focusOfChildComponentChanged(FocusChangeType) {
    if (impl) {
        if (!impl->hasPerformanceKeyFocus()) impl->heldPerformanceKeys.fill(false);
        if (!hasKeyboardFocus(true)) impl->cancelStageDrag();
    }
}
