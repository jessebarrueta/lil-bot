#include "PluginProcessor.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
void set(VocalProcessor& p, const char* id, float value) {
    auto* parameter = p.parameters.getParameter(id);
    check(parameter != nullptr, "Missing parameter");
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}
void stateAndPresets() {
    VocalProcessor p;
    check(p.getParameters().size() == vocal::Count, "Unexpected parameter contract");
    set(p, "tune.root", 9); set(p, "tune.scale", 2); set(p, "output.db", -9);
    p.loadFactory(3);
    check(p.values()[vocal::Root] == 9 && p.values()[vocal::Scale] == 2 && p.values()[vocal::OutputDb] == -9, "Preset overwrote song key or gain");
    p.toggleNote(1);
    check(p.values()[vocal::Scale] == 5 && vocal::noteMask(p.values()) == (0xAB5 ^ 2), "Keyboard did not preserve active scale when entering Custom");
    set(p, "synth.hold", 430); set(p, "synth.release", 710);
    juce::MemoryBlock state; p.getStateInformation(state);
    VocalProcessor restored; restored.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    check(restored.values() == p.values(), "Session did not round trip");
    const auto saved = restored.values();
    const char malformed[] = "not a vocal preset";
    restored.setStateInformation(malformed, sizeof(malformed));
    check(restored.values() == saved, "Malformed state mutated sound");
    auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), static_cast<int>(state.getSize()));
    check(xml != nullptr, "State XML missing");
    auto legacy = juce::ValueTree::fromXml(*xml);
    legacy.setProperty("schema", 1, nullptr);
    while(legacy.getNumChildren()>vocal::Source) legacy.removeChild(legacy.getNumChildren()-1,nullptr);
    legacy.removeChild(vocal::SynthRelease, nullptr); legacy.removeChild(vocal::SynthHold, nullptr);
    legacy.getChild(vocal::Amount).setProperty("value", 80, nullptr);
    juce::MemoryBlock oldState; juce::AudioProcessor::copyXmlToBinary(*legacy.createXml(), oldState);
    VocalProcessor migrated; migrated.setStateInformation(oldState.getData(), static_cast<int>(oldState.getSize()));
    check(migrated.values()[vocal::Amount] == 20 && migrated.values()[vocal::SynthHold] == 0 && migrated.values()[vocal::SynthRelease] == 45, "Old session envelope/intensity was not migrated");
    check(migrated.values()[vocal::Root] == 9 && migrated.values()[vocal::OutputDb] == -9, "Migration changed key or gain");
    xml->getFirstChildElement()->setAttribute("value", "1junk");
    juce::MemoryBlock invalid; juce::AudioProcessor::copyXmlToBinary(*xml, invalid);
    restored.setStateInformation(invalid.getData(), static_cast<int>(invalid.getSize()));
    check(restored.values() == saved, "Malformed numeric state accepted");
    xml->setTagName("AmpPlaygroundState");
    juce::AudioProcessor::copyXmlToBinary(*xml, invalid);
    restored.setStateInformation(invalid.getData(), static_cast<int>(invalid.getSize()));
    check(restored.values() == saved, "Guitar state accepted by vocal plugin");
    std::cout << "PASS session roundtrip, preset key preservation, custom keyboard, malformed state\n";
}
struct Host : juce::AudioPlayHead {
    double pos=0;
    juce::Optional<PositionInfo> getPosition() const override {
        PositionInfo info;
        info.setBpm(120.); info.setPpqPosition(pos); info.setIsPlaying(true); return info;
    }
};
void vocoder() {
    Host host;
    VocalProcessor p; p.setPlayHead(&host);
    check(p.roll.replace({{1,2,60},{1,2,64},{1,2,67}}),"Chord rejected");
    check(!p.roll.replace({{1,3,60},{2,3,60}}),"Overlap accepted");
    set(p,"robot.source",2); set(p,"synth.mix",100); set(p,"anchor.mode",1);
    juce::MemoryBlock data; p.getStateInformation(data);
    p.roll.replace({}); p.setStateInformation(data.getData(),int(data.getSize()));
    check(p.roll.snapshot().size()==3 && p.values()[vocal::Source]==2,"Chord recall failed");
    p.prepareToPlay(48000,512);
    juce::MidiBuffer midi;
    for(int pass=0;pass<2;pass++) {
        double re[3]{}, im[3]{},hz[]={261.6256,329.6276,391.9954};
        for(int i=0;i<72000;i+=512) {
            host.pos=i/24000.;
            juce::AudioBuffer<float> buf(2,512);
            for(int j=0;j<512;j++) {
                const auto t=6.28318530718*185*(i+j)/48000.;
                float v=float(.16*(std::sin(t)+.6*std::sin(2*t)));
                buf.setSample(0,j,v);buf.setSample(1,j,-v);
            }
            p.processBlock(buf,midi);
            for(int j=0;j<512;j++) {
                const auto t=i+j-p.getLatencySamples();
                const double v=buf.getSample(0,j);
                check(std::isfinite(v)&&std::abs(v)<1,"Unsafe vocoder output");
                if(t>=0 && (t<24000 || t>=48000)) check(std::abs(v)<1e-5,"Roll leaked through rest");
                if(t>25000 && t<47000) for(int k=0;k<3;k++) {
                    double a=t*6.28318530718*hz[k]/48000.;
                    re[k]+=v*std::cos(a);im[k]+=v*std::sin(a);
                }
            }
        }
        for(int k=0;k<3;k++) check(std::hypot(re[k],im[k])>60,"Missing chord pitch");
    }
    p.setPlayHead(nullptr);
    std::cout << "PASS host PPQ, loop, chord pitches, stereo, rests, score validation and recall\n";
}
void audioContract() {
    for (double rate : {44100., 48000., 96000.}) for (int inputs : {1, 2}) for (int outputs : {1, 2}) {
        VocalProcessor p;
        auto bus = p.getBusesLayout();
        bus.inputBuses.set(0, inputs == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
        bus.outputBuses.set(0, outputs == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
        if (inputs == 2 && outputs == 1) { check(!p.isBusesLayoutSupported(bus), "Unsupported downmix accepted"); continue; }
        check(p.setBusesLayout(bus), "Required vocal layout rejected");
        p.prepareToPlay(rate, 128);
        const auto latency = p.getLatencySamples();
        check(latency == (rate == 96000 ? 8192 : 4096), "Wrong latency");
        set(p, "tune.enabled", 0); set(p, "output.db", -6); set(p, "synth.mix", 90);
        juce::MidiBuffer midi;
        int frame = 0;
        while (frame < static_cast<int>(rate * .22)) {
            const int n = frame % 2 == 0 ? 79 : 271;
            juce::AudioBuffer<float> audio(outputs, n);
            for (int ch = 0; ch < outputs; ++ch) for (int i = 0; i < n; ++i)
                audio.setSample(ch, i, ch < inputs ? static_cast<float>((ch == 0 ? .2 : -.1) * std::sin(6.28318530718 * 211 * (frame + i) / rate)) : 9.f);
            p.processBlockBypassed(audio, midi);
            check(p.getLatencySamples() == latency, "Automation changed latency");
            if (frame > latency + 1500) for (int ch = 0; ch < outputs; ++ch) for (int i = 0; i < n; ++i) {
                const double amplitude = inputs == 1 || ch == 0 ? .2 : -.1;
                const auto expected = amplitude * std::sin(6.28318530718 * 211 * (frame + i - latency) / rate);
                check(std::abs(audio.getSample(ch, i) - expected) < 2e-6, "Host bypass/missing output input is not aligned unity");
            }
            check(p.reading().frequency == 0, "Host bypass left stale pitch markers");
            frame += n;
        }
        p.reset(); check(p.reading().frequency == 0 && p.outputPeak() == 0, "Reset retained meters");
        p.releaseResources();
    }
    std::cout << "PASS rates, mono/stereo buses, variable block sizes, fixed latency and unity host bypass\n";
}
}
int main() {
    juce::ScopedJuceInitialiser_GUI initialize;
    try { stateAndPresets(); audioContract(); vocoder(); return 0; }
    catch (const std::exception& e) { std::cerr << "FAIL " << e.what() << '\n'; return 1; }
}
