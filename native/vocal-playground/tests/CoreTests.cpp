#include "VocalParameters.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <limits>
#include <new>
#include <stdexcept>
#include <vector>

thread_local bool rendering = false;
std::atomic<int> allocations {0};
void* operator new(std::size_t n) { if (rendering) ++allocations; if (auto* p = std::malloc(n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new[](std::size_t n) { return ::operator new(n); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

namespace {
constexpr double tau = 6.283185307179586;
using Audio = std::array<std::vector<float>, 2>;
void check(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }
Audio vowel(double sr, double hz, double seconds = 1.3) {
    Audio audio {std::vector<float>(static_cast<std::size_t>(sr * seconds)), std::vector<float>(static_cast<std::size_t>(sr * seconds))};
    for (std::size_t i = 0; i < audio[0].size(); ++i) {
        const double phase = tau * hz * static_cast<double>(i) / sr;
        // Harmonic-rich monophonic fixture, not a claim of real singer quality.
        const auto sample = static_cast<float>(.15 * (std::sin(phase) + .45 * std::sin(2 * phase) + .22 * std::sin(3 * phase)));
        audio[0][i] = sample; audio[1][i] = -.7f * sample;
    }
    return audio;
}
void process(amp::VocalEngine& engine, Audio& audio, int block, bool bypass = false) {
    for (std::size_t offset = 0; offset < audio[0].size(); offset += static_cast<std::size_t>(block)) {
        float* pointers[] {audio[0].data() + offset, audio[1].data() + offset};
        const int count = static_cast<int>(std::min(static_cast<std::size_t>(block), audio[0].size() - offset));
        rendering = true;
        engine.process(pointers, 2, count, bypass);
        rendering = false;
    }
}
Audio render(const Audio& source, vocal::Values values, double sr = 48000, int block = 127, bool bypass = false) {
    auto audio = source;
    amp::VocalEngine engine; engine.prepare(sr);
    engine.setParameters(vocal::engineValues(values), values[vocal::SynthMix] / 100, values[vocal::OutputDb], vocal::tuningHardness(values), values[vocal::SynthHold] * .001f); engine.reset();
    process(engine, audio, block, bypass); return audio;
}
double energy(const std::vector<float>& samples, std::size_t start, std::size_t end) {
    double e = 0;
    for (auto i = start; i < end; ++i) e += samples[i] * samples[i];
    return e / static_cast<double>(end - start);
}
double fundamental(const std::vector<float>& samples, double sr, double expected) {
    const auto start = samples.size() / 2;
    const int low = static_cast<int>(sr / (expected * 1.08)), high = static_cast<int>(sr / (expected * .92));
    int best = low; double bestError = 1e100;
    for (int lag = low; lag <= high; ++lag) {
        double error = 0;
        for (std::size_t i = start; i + high < samples.size(); ++i) { const double d = samples[i] - samples[i + lag]; error += d * d; }
        if (error < bestError) { best = lag; bestError = error; }
    }
    return sr / best;
}
}
int main() {
    int failures = 0;
    const auto test = [&](const char* name, const std::function<void()>& run) {
        try { run(); std::cout << "PASS " << name << '\n'; }
        catch (const std::exception& e) { ++failures; std::cerr << "FAIL " << name << ": " << e.what() << '\n'; }
    };
    test("Scale masks and custom keyboard", [] {
        auto v = vocal::defaults(); check(vocal::noteMask(v) == 4095, "Default chromatic mask");
        v[vocal::Scale] = 1; check(vocal::noteMask(v) == 0xAB5, "C major");
        v[vocal::Root] = 9; v[vocal::Scale] = 2; check(vocal::noteMask(v) == 0xAB5, "A minor");
        v[vocal::Root] = 0; v[vocal::Scale] = 3; check(vocal::noteMask(v) == 0x295, "Major pentatonic");
        v[vocal::Scale] = 4; check(vocal::noteMask(v) == 0x4A9, "Minor pentatonic");
        v[vocal::Scale] = 5; for (int n = 0; n < 12; ++n) v[vocal::NoteC + n] = 0;
        check(vocal::noteMask(v) == 0, "Empty keyboard");
    });
    test("Expanded tuning range and envelope parameter mapping", [] {
        auto v = vocal::defaults(); v[vocal::Amount] = 25;
        check(vocal::engineValues(v)[amp::correctionIndex(0, amp::CorrectionAmount)] == 1 && vocal::tuningHardness(v) == 0, "Old maximum did not map to 25 percent");
        v[vocal::Amount] = 100; check(vocal::tuningHardness(v) == 1, "Maximum did not enable hard lock");
        v[vocal::SynthRelease] = 1200;
        check(std::abs(vocal::engineValues(v)[amp::sideIndex(0, amp::SynthRelease)] - 1.2f) < 1e-6, "Release mapping wrong");
    });
    test("Unity dry path and fixed alignment at supported sample rates", [] {
        for (double rate : {44100., 48000., 96000.}) {
            auto v = vocal::defaults(); v[vocal::TuneEnabled] = 0;
            const auto source = vowel(rate, 211, .3); const auto audio = render(source, v, rate, 13);
            amp::VocalEngine engine; engine.prepare(rate);
            const auto latency = static_cast<std::size_t>(engine.latencySamples());
            check(latency == (rate == 96000 ? 8192u : 4096u), "Unexpected fixed latency");
            for (int ch = 0; ch < 2; ++ch) for (std::size_t i = 0; i < audio[ch].size(); ++i)
                check(std::abs(audio[ch][i] - (i < latency ? 0.f : source[ch][i - latency])) < 1e-7, "Dry path coloured or misaligned");
            v[vocal::SynthMix] = 100; v[vocal::OutputDb] = -12;
            const auto bypassed = render(source, v, rate, 777, true);
            for (int ch = 0; ch < 2; ++ch) for (std::size_t i = latency + 2000; i < audio[ch].size(); ++i)
                check(std::abs(bypassed[ch][i] - source[ch][i - latency]) < 1e-7, "Bypass is not unity and aligned");
        }
    });
    test("Vocal correction and synth follow the selected target", [] {
        for (double rate : {44100., 48000., 96000.}) {
            auto v = vocal::defaults(); v[vocal::Amount] = 100; v[vocal::Retune] = 5;
            const auto source = vowel(rate, 226.5);
            const auto tuned = render(source, v, rate);
            check(std::abs(fundamental(tuned[0], rate, 220) - 220) < 2, "Correction did not converge on A3");
            v[vocal::SynthMix] = 100; v[vocal::Character] = 3;
            const auto synth = render(source, v, rate);
            check(energy(synth[0], synth[0].size() / 2, synth[0].size()) > .00001, "Synth silent on voiced input");
            check(std::abs(fundamental(synth[0], rate, 220) - 220) < 2, "Synth ignored correction target");
        }
    });
    test("Early note, intentional runs and the voice-following vocoder", [] {
        auto v=vocal::defaults(); v[vocal::Amount]=100;
        for(int mode:{1,2}) {
            amp::VocalEngine engine;
            engine.prepare(48000);
            engine.setParameters(vocal::engineValues(v),1,0,1,.08f);
            engine.setStudio(1,.55,mode,.1); engine.reset();
            auto a=vowel(48000,220), b=vowel(48000,246.94);
            process(engine,a,256); process(engine,b,127);
            double expected=mode==1 ? 220 : 246.94;
            check(engine.pitchReading().targetNote==(mode==1 ? 57 : 59),"Pitch anchor lost the phrase");
            check(energy(b[0],36000,48000)>.0001,"Follow mode silent");
            check(std::abs(fundamental(b[0],48000,expected)-expected)<3,"Carrier missed corrected pitch");
        }
    });
    test("Empty note mask bypasses tuning without disabling synth", [] {
        auto v = vocal::defaults(); v[vocal::Scale] = 5;
        for (int n = 0; n < 12; ++n) v[vocal::NoteC + n] = 0;
        const auto source = vowel(48000, 226.5); const auto dry = render(source, v);
        for (std::size_t i = 4096; i < dry[0].size(); ++i) check(std::abs(dry[0][i] - source[0][i - 4096]) < 1e-7, "No-note correction was not bypassed");
        v[vocal::SynthMix] = 100;
        const auto synth = render(source, v);
        check(energy(synth[0], 24000, synth[0].size()) > .00001, "Empty mask disabled synth");
    });
    test("Breath/noise does not sustain a synth note; original consonants survive", [] {
        auto source = vowel(48000, 220, 1.4);
        unsigned seed = 42;
        for (std::size_t i = 24000; i < source[0].size(); ++i) {
            seed = seed * 1664525u + 1013904223u;
            const float noise = (static_cast<float>(seed >> 8) / 16777216.f - .5f) * .22f;
            source[0][i] = source[1][i] = noise;
        }
        auto v = vocal::defaults(); v[vocal::SynthMix] = 100; v[vocal::SynthHold] = 0; v[vocal::SynthRelease] = 45;
        const auto synth = render(source, v);
        check(energy(synth[0], 50000, synth[0].size()) < 1e-8, "Synth sustained through unvoiced noise");
        v[vocal::SynthMix] = 0;
        const auto voice = render(source, v);
        for (std::size_t i = 50000; i < voice[0].size(); ++i) check(std::abs(voice[0][i] - source[0][i - 4096]) < 1e-5, "Unvoiced consonant altered after detector release");
    });
    test("Hold bridges missing pitch and release creates an independently adjustable tail", [] {
        auto source = vowel(48000, 220, 3);
        for (auto& channel : source) std::fill(channel.begin() + 24000, channel.end(), 0.f);
        auto v = vocal::defaults(); v[vocal::TuneEnabled] = 0; v[vocal::SynthMix] = 100;
        v[vocal::SynthHold] = 0; v[vocal::SynthRelease] = 20; const auto tight = render(source, v);
        v[vocal::SynthHold] = 300; const auto held = render(source, v);
        v[vocal::SynthHold] = 0; v[vocal::SynthRelease] = 240; const auto released = render(source, v);
        check(energy(held[0], 34000, 37000) > .0001, "Hold failed to bridge gap");
        check(energy(tight[0], 34000, 37000) < .000001, "Tight envelope did not close");
        check(energy(released[0], 34000, 37000) > 100 * energy(tight[0], 34000, 37000), "Release did not extend fade");
        check(energy(released[0], 132000, released[0].size()) < 1e-10 && energy(held[0], 132000, held[0].size()) < 1e-10, "Envelope stuck on");
    });
    test("Variable host blocks, reset, nonfinite input and no audio-thread allocation", [] {
        auto v = vocal::defaults(); v[vocal::SynthMix] = 50;
        const auto source = vowel(48000, 143.2, .8);
        const auto a = render(source, v, 48000, 1), b = render(source, v, 48000, 1021);
        for (std::size_t i = 0; i < a[0].size(); ++i) check(std::abs(a[0][i] - b[0][i]) < 1e-6, "Host block changes sound");
        auto hostile = source; hostile[0][3000] = std::numeric_limits<float>::quiet_NaN(); hostile[1][1000] = std::numeric_limits<float>::infinity();
        const auto safe = render(hostile, v);
        for (const auto& ch : safe) for (auto sample : ch) check(std::isfinite(sample), "Nonfinite output");
        amp::VocalEngine engine; engine.prepare(48000);
        engine.setParameters(vocal::engineValues(v), .5f, 0, vocal::tuningHardness(v), v[vocal::SynthHold] * .001f); engine.reset();
        auto once = source; process(engine, once, 127); engine.reset(); auto twice = source; process(engine, twice, 127);
        check(once == twice, "Transport reset left stale history");
        check(allocations.load() == 0, "Allocated in render callback");
    });
    return failures == 0 ? 0 : 1;
}
