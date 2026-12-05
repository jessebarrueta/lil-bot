#include "AmpEngine.h"
#include "Parameters.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iomanip>
#include <iostream>
#include <limits>
#include <new>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
thread_local bool rendering = false;
std::atomic<std::size_t> renderingAllocations {0};
constexpr double pi = 3.14159265358979323846;
}
void* operator new(std::size_t n) { if (rendering) ++renderingAllocations; if (void* p = std::malloc(n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new[](std::size_t n) { return ::operator new(n); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

namespace {
using namespace amp;
using Audio = std::array<std::vector<float>, 2>;
int passed = 0, failed = 0;
void require(bool ok, const std::string& message) { if (!ok) throw std::runtime_error(message); }
void test(const char* name, const std::function<void()>& run) {
    try { run(); ++passed; std::cout << "PASS " << name << '\n'; }
    catch (const std::exception& e) { ++failed; std::cerr << "FAIL " << name << ": " << e.what() << '\n'; }
}
Values cleanValues() {
    auto v = defaultValues(); v[GateEnabled] = v[CompressorEnabled] = 0; v[OutputGain] = .8f; v[Morph] = 0;
    for (int s = 0; s < 2; ++s) {
        v[sideIndex(s, Drive)] = v[sideIndex(s, DelayMix)] = v[sideIndex(s, ReverbMix)] = 0;
        v[sideIndex(s, ToneCutoff)] = 12000;
        v[sideIndex(s, SynthEnabled)] = v[sideIndex(s, PitchEnabled)] = 0;
    }
    return v;
}
Audio tones(double sr, double seconds, double first, double second = 0, double amplitude = .15) {
    const auto n = static_cast<std::size_t>(seconds * sr); Audio x {std::vector<float>(n), std::vector<float>(n)};
    for (std::size_t i = 0; i < n; ++i) { const double t = static_cast<double>(i) / sr; const auto value = static_cast<float>(amplitude * (std::sin(2*pi*first*t) + (second > 0 ? .7 * std::sin(2*pi*second*t) : 0))); x[0][i] = x[1][i] = value; }
    return x;
}
Audio render(Audio input, const Values& values, Mode mode = Mode::Live, double sr = 48000, int block = 64, Order order = defaultOrder) {
    Engine engine; engine.prepare(sr, block, mode); engine.setParameters(values); engine.setOrder(order); engine.reset();
    for (std::size_t at = 0; at < input[0].size(); at += static_cast<std::size_t>(block)) {
        const int n = static_cast<int>(std::min(static_cast<std::size_t>(block), input[0].size() - at));
        float* channels[] {input[0].data() + at, input[1].data() + at};
        engine.process(channels, 2, n, 120);
    }
    return input;
}
double rms(const std::vector<float>& x, std::size_t from = 0, std::size_t to = 0) {
    if (!to) to = x.size();
    double sum = 0; for (std::size_t i = from; i < to; ++i) sum += static_cast<double>(x[i]) * x[i];
    return std::sqrt(sum / static_cast<double>(std::max<std::size_t>(1, to - from)));
}
double peak(const std::vector<float>& x) { double p = 0; for (auto v : x) p = std::max(p, std::abs(static_cast<double>(v))); return p; }
double delta(const std::vector<float>& x, const std::vector<float>& y) { double p = 0; for (std::size_t i = 0; i < x.size(); ++i) p = std::max(p, std::abs(static_cast<double>(x[i]) - y[i])); return p; }
double spectralMagnitude(const std::vector<float>& x, double rate, double hz, std::size_t start, std::size_t length) {
    double real = 0, imaginary = 0;
    for (std::size_t i = 0; i < length; ++i) { const double phase = 2*pi*hz*static_cast<double>(i)/rate, window = .5 - .5*std::cos(2*pi*static_cast<double>(i)/static_cast<double>(length)); const double sample = x[start+i]*window; real += sample*std::cos(phase); imaginary -= sample*std::sin(phase); }
    return std::hypot(real, imaginary) * 4 / static_cast<double>(length);
}
double spectralPeak(const std::vector<float>& x, double rate, double expected) {
    const std::size_t n = static_cast<std::size_t>(rate), start = x.size() - n;
    double best = 0, frequency = expected;
    for (int step = -40; step <= 40; ++step) {
        const double f = expected * std::pow(2.0, (step * .5) / 1200), magnitude = spectralMagnitude(x, rate, f, start, n);
        if (magnitude > best) { best = magnitude; frequency = f; }
    }
    return frequency;
}
double cents(double actual, double expected) { return 1200*std::log2(actual/expected); }
Values synthValues() {
    auto v = cleanValues();
    for (int s = 0; s < 2; ++s) {
        v[sideIndex(s,SynthEnabled)] = 1; v[sideIndex(s,SynthMix)] = 1;
        v[sideIndex(s,SynthWave)] = v[sideIndex(s,SynthWave2)] = 3;
        v[sideIndex(s,SynthOscMix)] = 0; v[sideIndex(s,SynthGlide)] = 0;
        v[sideIndex(s,SynthAttack)] = .002f; v[sideIndex(s,SynthRelease)] = .02f;
        v[sideIndex(s,SynthCutoff)] = 8000;
    }
    return v;
}
}
int main(int argc, char** argv) {
    const bool benchmark = argc > 1 && std::strcmp(argv[1], "--benchmark") == 0;
    test("stable parameter IDs, preset bounds and routing serialization", [] {
        std::set<std::string> ids;
        for (std::size_t i=0;i<parameterCount;++i) { const auto& p=parameterSpecs()[i]; require(ids.insert(p.id).second,"duplicate parameter ID"); require(sanitizeValue(i,std::numeric_limits<float>::quiet_NaN())==p.defaultValue,"NaN fallback"); }
        for (const auto& preset : factoryPresets()) { require(validOrder(preset.snapshot.order),"invalid preset order"); for(std::size_t i=0;i<parameterCount;++i) require(sanitizeValue(i,preset.snapshot.values[i])==preset.snapshot.values[i],"preset out of range"); }
        auto o=defaultOrder; std::reverse(o.begin(),o.end()); require(decodeOrder(encodeOrder(o))==o,"order round trip"); o[0]=o[1]; require(!validOrder(o),"duplicate stage accepted");
    });
    test("clean comparison impulse measures reported delay at 44.1/48/96 kHz", [] {
        for(double sr : {44100.,48000.,96000.}) for(Mode mode : {Mode::Live,Mode::Studio}) {
            Engine e; e.prepare(sr,64,mode); auto v=cleanValues(); v[EffectsBypass]=1; e.setParameters(v); e.reset();
            const int delay=e.latencySamples(); Audio data {std::vector<float>(static_cast<std::size_t>(delay+256)),std::vector<float>(static_cast<std::size_t>(delay+256))}; data[0][0]=data[1][0]=.5f;
            for(std::size_t at=0;at<data[0].size();at+=64) { float* p[]{data[0].data()+at,data[1].data()+at}; e.process(p,2,static_cast<int>(std::min<std::size_t>(64,data[0].size()-at))); }
            const auto max=std::max_element(data[0].begin(),data[0].end()); require(static_cast<int>(max-data[0].begin())==delay,"wrong impulse delay");
            for(int i=0;i<delay;++i) require(data[0][static_cast<std::size_t>(i)]==0,"output before declared delay");
            require(std::abs(*max-std::tanh(.36)*.8)<1e-6,"clean comparison trim/guard changed");
            std::cout << "  latency " << (mode==Mode::Live?"Live":"Studio") << ' ' << sr << " Hz: " << delay << " samples (" << 1000*delay/sr << " ms)\n";
        }
    });
    test("linear A/B crossfade does not boost identical chains", [] {
        auto v=cleanValues(); for(std::size_t p=0;p<sideParameterCount;++p) v[3+sideParameterCount+p]=v[3+p];
        const auto source=tones(48000,.3,220.3); v[Morph]=0; const auto a=render(source,v); v[Morph]=.5; const auto mid=render(source,v); v[Morph]=1; const auto b=render(source,v);
        require(delta(a[0],mid[0])<1e-7 && delta(a[0],b[0])<1e-7,"correlated A/B gains are not unity");
    });
    test("Single ignores Morph automation and keeps chain B out of the audible mix", [] {
        for (Mode mode : { Mode::Live, Mode::Studio }) {
            auto single = cleanValues();
            single[ToneMode] = 0.f;
            single[Morph] = .82f;
            single[sideIndex(1, Drive)] = .97f;
            single[sideIndex(1, ToneCutoff)] = 500.f;
            auto reference = single;
            reference[ToneMode] = 1.f;
            reference[Morph] = 0.f;
            const auto source = tones(48000, .4, 223.7, 337.1);
            auto output = source;
            const auto expected = render(source, reference, mode);
            Engine engine; engine.prepare(48000, 64, mode); engine.setParameters(single); engine.reset();
            for (std::size_t at = 0; at < output[0].size(); at += 64) {
                single[Morph] = at % 128 == 0 ? 1.f : .25f;
                engine.setParameters(single);
                float* channels[] { output[0].data() + at, output[1].data() + at };
                engine.process(channels, 2, static_cast<int>(std::min<std::size_t>(64, output[0].size() - at)), 120);
            }
            require(delta(output[0], expected[0]) < 1e-7 && delta(output[1], expected[1]) < 1e-7,
                    "Single leaked the hidden chain through Morph automation");
            single[ToneMode] = 1.f;
            single[Morph] = .82f;
            const auto blended = render(source, single, mode);
            require(delta(blended[0], expected[0]) > .01, "Retained chain B cannot be heard after returning to Blend");
        }
    });
    test("audio output is independent of 32/64/128 and odd host block boundaries", [] {
        const auto source=tones(48000,.4,223.7,337.1); auto v=cleanValues(); v[sideIndex(0,DelayMix)]=.25; v[sideIndex(0,DelayTime)]=.04; v[sideIndex(0,DelaySync)]=0;
        for(Mode mode:{Mode::Live,Mode::Studio}) { const auto expected=render(source,v,mode,48000,32); for(int n:{64,128,137}) { const auto got=render(source,v,mode,48000,n); require(delta(expected[0],got[0])<1e-6,"block-dependent rendering"); } }
    });
    test("linked noise gate suppresses low level audio", [] {
        auto v=cleanValues(); const auto source=tones(48000,.4,440,0,.00002); v[GateEnabled]=0; const auto dry=render(source,v); v[GateEnabled]=1; const auto gated=render(source,v);
        require(rms(dry[0],10000)>1e-6,"disabled gate lost dry signal"); require(rms(gated[0],10000)<rms(dry[0],10000)*.001,"gate suppression below 60 dB");
    });
    test("post-reverb gate changes the audible tail", [] {
        auto source=tones(48000,1,220.3,0,.6); for(std::size_t i=4800;i<source[0].size();++i) source[0][i]=source[1][i]=0;
        auto v=cleanValues(); v[GateEnabled]=1; v[GateThreshold]=-20; v[GateHold]=0; v[GateRelease]=.02; v[sideIndex(0,ReverbMix)]=.8;
        const auto before=render(source,v); auto order=defaultOrder; std::rotate(order.begin(),order.begin()+1,order.end()); const auto after=render(source,v,Mode::Live,48000,64,order);
        const double a=rms(before[0],19200,38400),b=rms(after[0],19200,38400); std::cout<<"  gate tail RMS before="<<a<<" after="<<b<<'\n'; require(a>1e-6 && b<a*.2,"creative gate order not audible");
    });
    test("monophonic tracker accuracy and acquisition are measured separately", [] {
        for(double note:{82.4069,220.3,997.3}) {
            auto v=synthValues(); Engine e; e.prepare(48000,64,Mode::Live); e.setParameters(v); e.reset(); auto source=tones(48000,.5,note); int acquisition=-1;
            for(std::size_t at=0;at<source[0].size();at+=64) { float* p[]{source[0].data()+at,source[1].data()+at}; const int n=static_cast<int>(std::min<std::size_t>(64,source[0].size()-at)); e.process(p,2,n); if(acquisition<0 && e.trackingFrequency(0)>0) acquisition=static_cast<int>(at)+n; }
            const double error=cents(e.trackingFrequency(0),note); std::cout<<"  tracker "<<note<<" Hz: "<<e.trackingFrequency(0)<<" Hz, "<<error<<" cents, first estimate by "<<acquisition/48.0<<" ms\n";
            require(acquisition>0 && acquisition<4800,"no note within 100 ms fixture"); require(std::abs(error)<5,"steady tracker exceeds 5 cents"); require(e.latencySamples()==0,"tracker incorrectly reported as fixed delay");
            for(int side=0;side<2;++side) v[sideIndex(side,SynthEnabled)]=0;
            e.setParameters(v); std::array<float,64> zeroLeft{},zeroRight{}; float* silent[]{zeroLeft.data(),zeroRight.data()}; e.process(silent,2,64);
            require(e.trackingFrequency(0)==0.f && e.trackingConfidence(0)==0.f,"disabled synth exposes stale tracker telemetry");
        }
    });
    test("two oscillators have independent octave and blend controls", [] {
        auto v=synthValues(); v[sideIndex(0,SynthOctave)]=-1; v[sideIndex(0,SynthOctave2)]=1; v[sideIndex(0,SynthOscMix)]=.5;
        const auto out=render(tones(48000,1.6,220.3),v); const double low=spectralMagnitude(out[0],48000,110.15,28800,48000), high=spectralMagnitude(out[0],48000,440.6,28800,48000);
        require(low>.006 && high>.006,"one oscillator/octave missing"); require(spectralMagnitude(out[0],48000,220.3,28800,48000)<std::min(low,high)*.1,"unexpected original pitch in fully wet sine synth");
    });
    test("Studio pitch shifts off-bin single tones within five cents", [] {
        auto v=cleanValues(); v[sideIndex(0,PitchEnabled)]=1; v[sideIndex(0,PitchSemitones)]=-12;
        for(double f:{220.3,337.1}) { const auto out=render(tones(48000,1.7,f),v,Mode::Studio); const double found=spectralPeak(out[0],48000,f*.5),error=cents(found,f*.5); std::cout<<"  pitch "<<f<<" -> "<<found<<" Hz ("<<error<<" cents)\n"; require(std::abs(error)<=5,"Studio pitch tuning error"); require(rms(out[0],30000)>.01,"shifted audio missing"); }
    });
    test("Studio chord transposition retains both independent partials", [] {
        auto v=cleanValues(); v[sideIndex(0,PitchEnabled)]=1; v[sideIndex(0,PitchSemitones)]=-12;
        const auto out=render(tones(48000,1.7,220,330),v,Mode::Studio);
        for(double expected:{110.,165.}) { const double found=spectralPeak(out[0],48000,expected),magnitude=spectralMagnitude(out[0],48000,expected,33600,48000); std::cout<<"  chord partial "<<found<<" Hz, amplitude "<<magnitude<<'\n'; require(std::abs(cents(found,expected))<=10 && magnitude>.008,"missing/mistuned chord partial"); }
    });
    test("Studio active transients characterize smear around nominal delay", [] {
        constexpr std::size_t onset=12000,frames=24000;
        for(float shift:{-24.f,-12.f,7.f,12.f}) {
            auto v=cleanValues(); v[OutputGain]=1; v[sideIndex(0,PitchEnabled)]=1; v[sideIndex(0,PitchSemitones)]=shift;
            Audio impulse{std::vector<float>(frames),std::vector<float>(frames)}; impulse[0][onset]=impulse[1][onset]=.5f;
            const auto out=render(impulse,v,Mode::Studio); double energy=0,weighted=0,maximum=0; int first=-1,peakAt=0;
            for(std::size_t i=0;i<frames;++i) {
                const double x=out[0][i],magnitude=std::abs(x); if(magnitude>1e-5 && first<0) first=static_cast<int>(i);
                if(magnitude>maximum) { maximum=magnitude; peakAt=static_cast<int>(i); } energy+=x*x; weighted+=i*x*x;
            }
            require(first>=static_cast<int>(onset),"noncausal response before input transient"); require(energy>1e-6,"active transient vanished");
            const int peakOffset=peakAt-static_cast<int>(onset); require(peakOffset>1024 && peakOffset<3072,"transient center outside nominal window");
            std::cout<<"  Studio "<<shift<<" st transient: first>1e-5="<<first-static_cast<int>(onset)<<", peak="<<peakOffset<<", energy-centroid="<<weighted/energy-onset<<" samples; nominal2048\n";
        }
        // Shifted impulses are not pure delayed impulses. The fixed dry/bypass
        // delay remains2048; a phase-vocoder smear can have earlier energy.
    });
    test("Studio pitch keeps stereo isolation and neutral output transparency", [] {
        auto v=cleanValues(); auto input=tones(48000,.7,223.7); std::fill(input[1].begin(),input[1].end(),0);
        const auto dry=render(input,v,Mode::Studio); v[sideIndex(0,PitchEnabled)]=1; v[sideIndex(0,PitchSemitones)]=0; const auto neutral=render(input,v,Mode::Studio); require(delta(dry[0],neutral[0])<1e-7,"neutral pitch changed delayed dry audio");
        v[sideIndex(0,PitchSemitones)]=-12; const auto shifted=render(input,v,Mode::Studio); require(peak(shifted[1])==0,"spectral pitch leaked between stereo channels");
    });
    test("Live original-audio pitch controls cannot add hidden delay", [] {
        auto v=cleanValues(); const auto source=tones(48000,.3,220,330),dry=render(source,v); v[sideIndex(0,PitchEnabled)]=1; v[sideIndex(0,PitchSemitones)]=-24; const auto unchanged=render(source,v); require(delta(dry[0],unchanged[0])==0,"Live unexpectedly uses the Studio pitch buffer");
    });
    test("arbitrary stereo input and invalid values remain finite and bounded", [] {
        auto v=defaultValues(); for(std::size_t i=0;i<v.size();++i) v[i]=i%3==0?std::numeric_limits<float>::quiet_NaN():(i%3==1?1e20f:-1e20f);
        auto x=tones(48000,.3,70,4000,100); for(std::size_t i=0;i<x[0].size();i+=997) x[0][i]=std::numeric_limits<float>::infinity();
        for(Mode mode:{Mode::Live,Mode::Studio}) { auto result=render(x,v,mode); for(const auto& channel:result) for(float y:channel) require(std::isfinite(y)&&std::abs(y)<=1,"unsafe output"); }
    });
    test("rendering, automation and rapid routing/recalls allocate no heap", [] {
        Engine e; e.prepare(96000,128,Mode::Studio); auto v=synthValues(); v[sideIndex(0,PitchEnabled)]=1; e.setParameters(v); e.reset(); std::array<float,128> left{},right{}; float* p[]{left.data(),right.data()};
        const auto initial=renderingAllocations.load();
        for(int block=0;block<600;++block) {
            for(int i=0;i<128;++i) left[static_cast<std::size_t>(i)]=right[static_cast<std::size_t>(i)]=static_cast<float>(.1*std::sin(2*pi*220*(block*128+i)/96000));
            rendering=true; if(block%7==0) { v[Morph]=static_cast<float>((block%100)/100.0); e.setParameters(v); }
            if(block%13==0) { auto o=defaultOrder; std::rotate(o.begin(),o.begin()+((block/13)%8),o.end()); e.setOrder(o); }
            if(block%29==0) { Snapshot s{v,defaultOrder}; e.applySnapshot(s); }
            e.process(p,2,128); rendering=false;
        }
        require(renderingAllocations.load()==initial,"audio path allocated memory");
    });
    test("Studio routing and rapid recalls prewarm without a silent gap", [] {
        auto values=cleanValues(); Engine e; e.prepare(48000,64,Mode::Studio); e.setParameters(values); e.reset();
        auto audio=tones(48000,.6,440); auto changed=defaultOrder; std::swap(changed[4],changed[5]);
        for(std::size_t at=0;at<audio[0].size();at+=64) {
            if(at==9600) e.applySnapshot({values,changed});
            if(at==9728) { auto latest=values; latest[sideIndex(0,ToneCutoff)]=8000; e.applySnapshot({latest,defaultOrder}); e.setParameters(latest); }
            float* p[]{audio[0].data()+at,audio[1].data()+at}; e.process(p,2,static_cast<int>(std::min<std::size_t>(64,audio[0].size()-at)));
        }
        const double baseline=rms(audio[0],4800,9600);
        double lowest=baseline; for(std::size_t at=9600;at<19200;at+=480) lowest=std::min(lowest,rms(audio[0],at,at+480));
        std::cout<<"  Studio recall minimum10ms RMS="<<lowest<<", baseline="<<baseline<<'\n';
        require(lowest>baseline*.7,"fresh Studio bank caused a dropout");
    });
    test("clean tracking reference preserves low-E synth after a full octave shift", [] {
        auto v=synthValues(); v[sideIndex(0,PitchEnabled)]=1; v[sideIndex(0,PitchSemitones)]=-12;
        auto o=defaultOrder; std::swap(o[2],o[3]); const auto out=render(tones(48000,1.7,82.4069),v,Mode::Studio,48000,64,o);
        const double expected=82.4069*.5, found=spectralPeak(out[0],48000,expected);
        require(std::abs(cents(found,expected))<=5,"low-E reference/octave lost");
        require(spectralMagnitude(out[0],48000,expected,33600,48000)>.005,"low-E synth silence");
    });
    test("rate/block matrix remains audible and bounded", [] {
        for(double sr:{44100.,48000.,96000.}) for(int block:{32,64,128}) for(Mode mode:{Mode::Live,Mode::Studio}) {
            auto v=factoryPresets()[13].snapshot.values; const auto out=render(tones(sr,.3,110),v,mode,sr,block); require(rms(out[0])>.001,"silent Deep fixture"); for(float x:out[0]) require(std::isfinite(x)&&std::abs(x)<1,"matrix output invalid");
        }
    });
    if(benchmark) {
        std::cout<<"BENCHMARK milliseconds per stereo callback, synthetic sustained guitar; this is not a Mac/interface round-trip measurement\n";
        for(double sr:{44100.,48000.,96000.}) for(int block:{32,64,128}) for(Mode mode:{Mode::Live,Mode::Studio}) {
            Engine e; e.prepare(sr,block,mode); auto v=factoryPresets()[13].snapshot.values;
            if(mode==Mode::Studio) for(int s=0;s<2;++s) { v[sideIndex(s,PitchEnabled)]=1; v[sideIndex(s,PitchSemitones)]=-12; }
            e.setParameters(v); e.reset(); std::vector<float> left(static_cast<std::size_t>(block)),right(static_cast<std::size_t>(block)); float* p[]{left.data(),right.data()}; std::vector<double> costs; const int iterations=static_cast<int>(sr*1.5/block); costs.reserve(static_cast<std::size_t>(iterations));
            for(int b=0;b<iterations;++b) {
                for(int i=0;i<block;++i) { left[static_cast<std::size_t>(i)]=static_cast<float>(.2*std::sin(2*pi*110*(b*block+i)/sr)); right[static_cast<std::size_t>(i)]=static_cast<float>(.2*std::sin(2*pi*164.81*(b*block+i)/sr)); }
                const auto start=std::chrono::steady_clock::now(); e.process(p,2,block); const auto end=std::chrono::steady_clock::now(); costs.push_back(std::chrono::duration<double,std::milli>(end-start).count());
            }
            std::sort(costs.begin(),costs.end()); double total=0; for(auto c:costs) total+=c;
            std::cout<<"  "<<(mode==Mode::Live?"Live":"Studio")<<" "<<sr<<" / "<<block<<": mean="<<total/costs.size()<<" p99.9="<<costs[static_cast<std::size_t>(std::floor((costs.size()-1)*.999))]<<" max="<<costs.back()<<" deadline="<<1000*block/sr<<'\n';
        }
    }
    std::cout << passed << " passed, " << failed << " failed\n";
    return failed==0?0:1;
}
