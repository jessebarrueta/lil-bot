#include "PluginEditor.h"
#include <cmath>

namespace {
const juce::Colour paper(0xfff3ecdd), panel(0xffe9dfcb), ink(0xff292a28), muted(0xff6d6b61), orange(0xffc55d35), blue(0xff316e8c);
void text(juce::Graphics& g, const juce::String& s, juce::Rectangle<int> bounds, float size, juce::Colour colour = ink) {
    g.setColour(colour); g.setFont(juce::FontOptions(size));
    g.drawFittedText(s, bounds, juce::Justification::centredLeft, 1);
}
juce::String noteName(int midi) {
    return juce::String(vocal::noteNames[((midi % 12) + 12) % 12]) + juce::String(midi / 12 - 1);
}
}
void VocalNoteButton::paintButton(juce::Graphics& g, bool hovered, bool down) {
    const auto bounds = getLocalBounds().toFloat().reduced(.8f);
    auto fill = getToggleState() ? (black ? ink : juce::Colour(0xfffffbf1))
                                 : (black ? juce::Colour(0xff696458) : juce::Colour(0xffc8beab));
    if (hovered || down) fill = fill.brighter(.12f);
    g.setColour(fill); g.fillRoundedRectangle(bounds, 4.f);
    g.setColour(input ? blue : juce::Colour(0xffbcae95));
    g.drawRoundedRectangle(bounds, 4.f, input ? 2.f : .8f);
    g.setColour(black ? paper : ink); g.setFont(juce::FontOptions(12.f));
    g.drawText(getButtonText(), getLocalBounds().withTrimmedTop(getHeight() - 24), juce::Justification::centred, false);
    const float markerTop = black ? 6.f : 50.f;
    if (input) { g.setColour(blue.brighter(.2f)); g.fillEllipse(5.f, markerTop, 6.f, 6.f); }
    if (target) {
        const float x = static_cast<float>(getWidth()) - 9.f;
        juce::Path diamond; diamond.startNewSubPath(x, markerTop - 1.f); diamond.lineTo(x + 4.f, markerTop + 3.f);
        diamond.lineTo(x, markerTop + 7.f); diamond.lineTo(x - 4.f, markerTop + 3.f); diamond.closeSubPath();
        g.setColour(orange.brighter(.15f)); g.fillPath(diamond);
    }
}
VocalEditor::VocalEditor(VocalProcessor& p) : AudioProcessorEditor(p), processor(p) {
    look.setColour(juce::ResizableWindow::backgroundColourId, paper);
    look.setColour(juce::Slider::rotarySliderFillColourId, orange);
    look.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xffd5c8af));
    look.setColour(juce::Slider::thumbColourId, orange);
    look.setColour(juce::Slider::textBoxTextColourId, ink);
    look.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    look.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    look.setColour(juce::ComboBox::backgroundColourId, paper);
    look.setColour(juce::ComboBox::textColourId, ink);
    look.setColour(juce::ComboBox::outlineColourId, juce::Colour(0xffcbbca1));
    look.setColour(juce::ComboBox::arrowColourId, ink);
    look.setColour(juce::PopupMenu::backgroundColourId, paper);
    look.setColour(juce::PopupMenu::textColourId, ink);
    look.setColour(juce::PopupMenu::highlightedBackgroundColourId, orange);
    look.setColour(juce::ToggleButton::textColourId, ink);
    look.setColour(juce::ToggleButton::tickColourId, orange);
    look.setColour(juce::ToggleButton::tickDisabledColourId, muted);
    setLookAndFeel(&look);
    preset.setTitle("Vocal preset");
    preset.setTextWhenNothingSelected("Custom sound");
    for (std::size_t i = 0; i < vocal::presets().size(); ++i) preset.addItem(vocal::presets()[i].name, static_cast<int>(i) + 1);
    preset.onChange = [this] { if (preset.getSelectedId() > 0) processor.loadFactory(preset.getSelectedId() - 1); };
    addAndMakeVisible(preset);
    addCombo(key, vocal::Root, {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"});
    addCombo(scale, vocal::Scale, {"Chromatic", "Major", "Minor", "Major pentatonic", "Minor pentatonic", "Custom"});
    addCombo(character, vocal::Character, {"Soft", "Reed", "Glass", "Deep"});
    addSlider(amount, vocal::Amount, " %"); addSlider(speed, vocal::Retune, " ms");
    addSlider(mix, vocal::SynthMix, " %"); addSlider(brightness, vocal::Brightness, " %");
    addSlider(octave, vocal::Octave, " oct"); addSlider(output, vocal::OutputDb, " dB");
    addSlider(hold, vocal::SynthHold, " ms"); addSlider(release, vocal::SynthRelease, " ms");
    hold.setTooltip("Keep the last detected synth note through tracking gaps, then begin Release.");
    release.setTooltip("Fade the synth after Note hold expires. Longer values create lingering robot tones.");
    output.setSliderStyle(juce::Slider::LinearHorizontal);
    addAndMakeVisible(tune); addAndMakeVisible(compare);
    tune.setTitle("Enable pitch correction"); compare.setTitle("Hear original voice");
    buttonAttachments.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.parameters, "tune.enabled", tune));
    buttonAttachments.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.parameters, "compare", compare));
    for (int i = 0; i < 12; ++i) {
        auto& button = notes[static_cast<std::size_t>(i)];
        button.setTitle("Allow " + juce::String(vocal::noteNames[i]));
        button.setTooltip("Allow or exclude " + juce::String(vocal::noteNames[i]) + " in every octave. Editing switches the scale to Custom.");
        button.setClickingTogglesState(true);
        button.onClick = [this, i] { processor.toggleNote(i); timerCallback(); };
        addAndMakeVisible(button);
    }
    addAndMakeVisible(source); source.setTitle("Layer");
    source.addItemList({"Synth", "Vocoder / Follow voice", "Vocoder / Piano roll"},1);
    addCombo(anchor,vocal::Anchor,{"Follow pitch","Anchor early note","Anchor + allow runs"});
    addSlider(window,vocal::Window," ms"); window.setSliderStyle(juce::Slider::LinearHorizontal);
    addSlider(rollMix,vocal::SynthMix," %");
    rollMix.setTitle("Vocoder blend"); rollMix.setSliderStyle(juce::Slider::LinearHorizontal);
    rollMix.setTextBoxStyle(juce::Slider::TextBoxRight,false,66,26);
    addSlider(clarity,vocal::Clarity," %");
    addChildComponent(piano); addAndMakeVisible(page);
    source.onChange=[this] {
        int mode=source.getSelectedId()-1;
        auto set=[this](const char* id,float value) {
            auto* param=processor.parameters.getParameter(id);
            param->beginChangeGesture();
            param->setValueNotifyingHost(param->convertTo0to1(value));
            param->endChangeGesture();
        };
        set("robot.source",float(mode));
        if(mode && processor.values()[vocal::SynthMix]<.01f) set("synth.mix",100);
        piano.setVisible(mode==2); timerCallback();
    };
    page.onClick=[this]{
        if(!piano.isVisible() && source.getSelectedId()!=3)
            source.setSelectedId(3,juce::sendNotificationSync);
        else piano.setVisible(!piano.isVisible());
        timerCallback();
    };
    setSize(800, 720);
    setResizable(false, false);
    timerCallback(); startTimerHz(24);
}
VocalEditor::~VocalEditor() { stopTimer(); setLookAndFeel(nullptr); }
void VocalEditor::addSlider(juce::Slider& slider, vocal::Parameter index, const juce::String& suffix) {
    slider.setTitle(vocal::specs()[index].name);
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 100, 24);
    slider.setTextValueSuffix(suffix); slider.setNumDecimalPlacesToDisplay(index == vocal::Amount ? 2 : index == vocal::OutputDb ? 1 : 0);
    slider.setDoubleClickReturnValue(true, vocal::specs()[index].initial);
    addAndMakeVisible(slider);
    sliderAttachments.push_back(std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(processor.parameters, vocal::specs()[index].id, slider));
    slider.textFromValueFunction = [index](double value) { return juce::String(value, index == vocal::Amount ? 2 : index == vocal::OutputDb ? 1 : 0); };
    slider.setColour(juce::Slider::textBoxTextColourId, ink);
    slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    slider.updateText();
}
void VocalEditor::addCombo(juce::ComboBox& combo, vocal::Parameter index, const juce::StringArray& items) {
    combo.setTitle(vocal::specs()[index].name); combo.addItemList(items, 1); addAndMakeVisible(combo);
    comboAttachments.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(processor.parameters, vocal::specs()[index].id, combo));
}
void VocalEditor::resized() {
    rollMix.setBounds(168,665,280,33);
    source.setBounds(380,69,235,34); page.setBounds(625,69,140,34);
    piano.setBounds(27,111,746,555);
    anchor.setBounds(42,560,197,30);window.setBounds(42,599,320,39);
    clarity.setBounds(434,427,135,105);
    preset.setBounds(28, 112, 246, 34); compare.setBounds(625, 33, 150, 28);
    amount.setBounds(45, 202, 190, 140); speed.setBounds(296, 202, 190, 140); mix.setBounds(547, 202, 190, 140);
    tune.setBounds(40, 344, 185, 26);
    character.setBounds(556, 344, 182, 30);
    key.setBounds(88, 402, 70, 30); scale.setBounds(167, 402, 211, 30);
    constexpr int whites[] {0, 2, 4, 5, 7, 9, 11};
    constexpr int blacks[] {1, 3, 6, 8, 10}, positions[] {1, 2, 4, 5, 6};
    for (int i = 0; i < 7; ++i) notes[static_cast<std::size_t>(whites[i])].setBounds(42 + i * 47, 447, 46, 76);
    for (int i = 0; i < 5; ++i) {
        auto& note = notes[static_cast<std::size_t>(blacks[i])];
        note.setBounds(42 + positions[i] * 47 - 15, 447, 29, 47); note.toFront(false);
    }
    brightness.setBounds(434, 427, 135, 105); octave.setBounds(608, 427, 135, 105);
    hold.setBounds(434, 553, 135, 105); release.setBounds(608, 553, 135, 105);
    output.setBounds(541, 667, 205, 28);
}
void VocalEditor::paint(juce::Graphics& g) {
    g.fillAll(paper);
    if(!piano.isVisible()) { g.setColour(panel); g.fillRoundedRectangle(26.f, 179.f, 748.f, 208.f, 14.f); }
    text(g, "ENORMOUS BRAIN / VOICE IN, CHARACTER OUT", {28, 17, 520, 20}, 12, muted);
    text(g, "Vocal Playground", {26, 39, 580, 49}, 36);
    text(g, "STUDIO  /  ALPHA 0.2", {29, 85, 290, 18}, 12, orange);
    const int mode=source.getSelectedId()-1;
    if(piano.isVisible()) {
        text(g,"VOICE / VOCODER",{29,669,135,24},13,muted);
        text(g,"OUTPUT",{476,669,67,24},11,muted);return;
    }
    text(g, description, {294, 112, 468, 34}, 14, muted);
    text(g, "TUNE INTENSITY", {78, 185, 180, 25}, 13);
    text(g, "RETUNE SPEED", {327, 185, 180, 25}, 13);
    text(g, mode?"VOICE / VOCODER":"VOICE / SYNTH", {578, 185, 180, 25}, 13);
    const auto values = processor.values();
    const auto h = vocal::tuningHardness(values);
    const auto response = values[vocal::Retune] * (1 - h) * (1 - h) + .5f * h;
    text(g, h >= 1 ? "Hard lock / 0.5 ms response" : "Response " + juce::String(response, 1) + " ms", {279, 345, 260, 24}, 12, muted);
    text(g, "KEY", {42, 402, 45, 30}, 12, muted);
    text(g, mode?"CONSONANTS":"BRIGHTNESS", {455, 401, 150, 25}, 12, muted);
    if(mode!=2) text(g, "SYNTH OCTAVE", {626, 401, 146, 25}, 12, muted);
    text(g, pitchText, {42, 526, 350, 23}, 12, blue);
    text(g, "Opening window", {251,563,132,24},12,muted);
    if(mode) {
        text(g, "100% gives you the vocoder alone.", {442,554,310,24},14,blue);
        text(g, mode==2?"Play Logic where you drew notes.":"The carrier follows your tuned vocal.", {442,583,320,24},13,muted);
        text(g, "Raise Consonants for clearer S and T sounds.", {442,610,320,24},13,muted);
    }
    if(!mode) text(g, "NOTE HOLD", {455, 531, 150, 25}, 12, muted);
    if(!mode) text(g, "RELEASE", {626, 531, 146, 25}, 12, muted);
    text(g, "Recorded vocals / one singer at a time", {29, 675, 350, 20}, 12, muted);
    text(g, "OUTPUT", {476, 669, 67, 24}, 11, muted);
    g.setColour(peak >= 1.f ? orange : blue);
    g.fillRoundedRectangle(755.f, 668.f, 7.f, 28.f * std::clamp(peak, 0.f, 1.f), 3.f);
}
void VocalEditor::timerCallback() {
    const auto v = processor.values();
    speed.setEnabled(v[vocal::TuneEnabled] > .5f && v[vocal::Amount] < 100);
    int mode=int(v[vocal::Source]);
    source.setSelectedId(mode+1,juce::dontSendNotification);
    if(mode!=2) piano.setVisible(false);
    bool main=!piano.isVisible(); rollMix.setVisible(!main);
    for(juce::Component* c : std::initializer_list<juce::Component*>{&preset,&key,&scale,&amount,&speed,&mix,&tune,&anchor,&window})
        c->setVisible(main);
    for(auto& n:notes) n.setVisible(main);
    character.setVisible(main&&!mode); brightness.setVisible(main&&!mode);
    hold.setVisible(main&&!mode); release.setVisible(main&&!mode);
    clarity.setVisible(main&&mode); octave.setVisible(main&&mode!=2);
    window.setEnabled(v[vocal::Anchor]>.5f);
    page.setButtonText(main?"Piano roll":"Voice controls");
    const auto current = mode ? -1 : vocal::matchingPreset(v);
    preset.setSelectedId(current + 1, juce::dontSendNotification);
    description = current >= 0 ? vocal::presets()[static_cast<std::size_t>(current)].description : "Your sound. Key and scale stay with the song.";
    const auto now = processor.readingSerial();
    staleFrames = now == serial ? staleFrames + 1 : 0; serial = now;
    piano.tick(staleFrames<=5);
    auto reading = staleFrames > 5 ? amp::PitchReading {} : processor.reading();
    if (v[vocal::Compare] > .5f) reading = {};
    const auto mask = vocal::noteMask(v);
    if (v[vocal::TuneEnabled] < .5f || v[vocal::Amount] <= 0 || mask == 0) reading.targetNote = -1;
    if (reading.targetNote >= 0 && (mask & (1u << (reading.targetNote % 12))) == 0) reading.targetNote = -1;
    int input = -1;
    if (reading.frequency > 0) input = static_cast<int>(std::lround(69 + 12 * std::log2(reading.frequency / 440)));
    for (int n = 0; n < 12; ++n) {
        auto& button = notes[static_cast<std::size_t>(n)];
        const bool allowed = (mask & (1u << n)) != 0;
        const bool in = input >= 0 && input % 12 == n, target = reading.targetNote >= 0 && reading.targetNote % 12 == n;
        const bool black = n == 1 || n == 3 || n == 6 || n == 8 || n == 10;
        button.setToggleState(allowed, juce::dontSendNotification);
        button.setButtonText(vocal::noteNames[n]);
        button.input = in; button.target = target; button.black = black;
    }
    if (mask == 0) pitchText = "No notes allowed / correction off. Select a note to resume.";
    else if (input >= 0) pitchText = "Input (blue) " + noteName(input) + (reading.targetNote >= 0 ? "     Target (orange) " + noteName(reading.targetNote) : "     Listening / correction off");
    else pitchText = v[vocal::Compare] > .5f ? "Original voice / timing aligned" : "Play a vocal / input and target notes will light up here";
    peak = staleFrames > 5 ? 0.f : std::max(processor.outputPeak(), peak * .85f);
    repaint();
}
