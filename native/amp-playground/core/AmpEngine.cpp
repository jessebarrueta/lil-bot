#include "AmpEngine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace amp {
namespace {
constexpr double pi = 3.14159265358979323846;
constexpr double tau = 2.0 * pi;
constexpr double trackingFloor = 0.0015;
inline double finite(double v) noexcept { return std::isfinite(v) ? v : 0.0; }
inline double bound(double v, double lo, double hi) noexcept { return std::clamp(finite(v), lo, hi); }
inline double coefficient(double seconds, double rate) noexcept { return std::exp(-1.0 / (std::max(0.00001, seconds) * rate)); }
inline double dbGain(double db) noexcept { return std::pow(10.0, db / 20.0); }
inline double follow(double now, double target, double c) noexcept { return target + c * (now - target); }
struct Stereo { double l = 0, r = 0; };
inline Stereo operator+(Stereo a, Stereo b) noexcept { return { a.l + b.l, a.r + b.r }; }
inline Stereo operator*(Stereo a, double v) noexcept { return { a.l * v, a.r * v }; }

// Epoch-tagged delay storage makes a preset recall O(1), even at 192 kHz.
// A reset never clears seconds of audio from the real-time thread. Epoch zero
// is reserved; the practically unreachable wrap is handled in prepare/reset,
// with uint64_t making wrap impossible over a useful plug-in lifetime.
class History {
    std::vector<double> samples;
    std::vector<std::uint64_t> tags;
    std::uint64_t epoch = 1;
public:
    void prepare(std::size_t n) { samples.assign(n, 0); tags.assign(n, 0); epoch = 1; }
    void reset() noexcept { ++epoch; }
    std::size_t size() const noexcept { return samples.size(); }
    double get(std::size_t i) const noexcept { return tags[i] == epoch ? samples[i] : 0.0; }
    void set(std::size_t i, double v) noexcept { samples[i] = v; tags[i] = epoch; }
    void add(std::size_t i, double v) noexcept { set(i, get(i) + v); }
};

struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    std::array<double, 2> z1 {}, z2 {};
    void reset() noexcept { z1 = {}; z2 = {}; }
    void lowpass(double hz, double q, double rate) noexcept {
        hz = std::clamp(hz, 10.0, rate * 0.45);
        const double w = tau * hz / rate, cs = std::cos(w), sn = std::sin(w), alpha = sn / (2 * q);
        const double norm = 1.0 / (1 + alpha);
        b0 = (1 - cs) * 0.5 * norm; b1 = (1 - cs) * norm; b2 = b0;
        a1 = -2 * cs * norm; a2 = (1 - alpha) * norm;
    }
    void highpass(double hz, double q, double rate) noexcept {
        const double w = tau * hz / rate, cs = std::cos(w), alpha = std::sin(w) / (2 * q), norm = 1 / (1 + alpha);
        b0 = (1 + cs) * 0.5 * norm; b1 = -(1 + cs) * norm; b2 = b0;
        a1 = -2 * cs * norm; a2 = (1 - alpha) * norm;
    }
    double sample(double x, int ch) noexcept {
        const double y = b0 * x + z1[ch];
        z1[ch] = b1 * x - a1 * y + z2[ch]; z2[ch] = b2 * x - a2 * y;
        if (std::abs(z1[ch]) < 1e-20) z1[ch] = 0;
        if (std::abs(z2[ch]) < 1e-20) z2[ch] = 0;
        return y;
    }
    Stereo process(Stereo x) noexcept { return { sample(x.l, 0), sample(x.r, 1) }; }
};

struct NoiseGate {
    double rate = 48000, detectorAttack = 0, detectorRelease = 0, env = 0, gain = 0;
    double threshold = 0.001, attack = 0, release = 0, amount = 1, amountTarget = 1, smoothing = 0;
    int holdFrames = 0, hold = 0;
    bool open = false;
    void prepare(double sr) noexcept { rate = sr; detectorAttack = coefficient(.001, sr); detectorRelease = coefficient(.020, sr); smoothing = coefficient(.006, sr); reset(); }
    void reset() noexcept { env = gain = 0; hold = 0; open = false; amount = amountTarget; }
    void parameters(const Values& v, bool initial) noexcept {
        threshold = dbGain(v[GateThreshold]); attack = coefficient(v[GateAttack], rate); release = coefficient(v[GateRelease], rate);
        holdFrames = static_cast<int>(v[GateHold] * rate); amountTarget = v[GateEnabled];
        if (initial) amount = amountTarget;
    }
    Stereo process(Stereo x) noexcept {
        const double peak = std::max(std::abs(x.l), std::abs(x.r));
        env = follow(env, peak, peak > env ? detectorAttack : detectorRelease);
        if (env >= threshold) { open = true; hold = holdFrames; }
        else if (open && env >= threshold * 0.6309573445) hold = holdFrames;
        else if (hold > 0) --hold;
        else open = false;
        gain = follow(gain, open ? 1.0 : 0.0, open ? attack : release);
        if (gain < 1e-7) gain = 0;
        amount = follow(amount, amountTarget, smoothing);
        return x * (1 - amount + amount * gain);
    }
};

struct Compressor {
    double rate = 48000, envelope = 0, reduction = 1, attack = 0, release = 0;
    double threshold = -24, ratio = 3, makeup = 1, amount = 1, amountTarget = 1, smoothing = 0;
    void prepare(double sr) noexcept { rate = sr; smoothing = coefficient(.006, sr); reset(); }
    void reset() noexcept { envelope = 0; reduction = 1; amount = amountTarget; }
    void parameters(const Values& v, bool initial) noexcept {
        threshold = v[CompressorThreshold]; ratio = v[CompressorRatio]; makeup = dbGain(v[CompressorMakeup]);
        attack = coefficient(v[CompressorAttack], rate); release = coefficient(v[CompressorRelease], rate);
        amountTarget = v[CompressorEnabled]; if (initial) amount = amountTarget;
    }
    Stereo process(Stereo x) noexcept {
        const double peak = std::max(std::abs(x.l), std::abs(x.r));
        envelope = follow(envelope, peak, peak > envelope ? attack : release);
        const double level = 20 * std::log10(std::max(1e-12, envelope)), over = level - threshold;
        double reductionDb = 0;
        // Six-decibel soft knee, no lookahead or detector buffering.
        if (over >= 3) reductionDb = (1 / ratio - 1) * over;
        else if (over > -3) reductionDb = (1 / ratio - 1) * (over + 3) * (over + 3) / 12;
        const double target = dbGain(reductionDb);
        reduction = follow(reduction, target, target < reduction ? attack : release);
        amount = follow(amount, amountTarget, smoothing);
        return x * (1 - amount + amount * reduction * makeup);
    }
};

inline double blep(double phase, double inc) noexcept {
    if (phase < inc) { const double t = phase / inc; return 2 * t - t * t - 1; }
    if (phase > 1 - inc) { const double t = (phase - 1) / inc; return t * t + 2 * t + 1; }
    return 0;
}
inline double oscillator(double phase, double inc, const std::array<double, 4>& weights) noexcept {
    double out = 0;
    if (weights[0] > 1e-6) out += weights[0] * (2 * phase - 1 - blep(phase, inc));
    if (weights[1] > 1e-6) out += weights[1] * ((phase < .5 ? 1 : -1) + blep(phase, inc) - blep(phase < .5 ? phase + .5 : phase - .5, inc));
    if (weights[2] > 1e-6 || weights[3] > 1e-6) {
        const double theta = tau * phase, sine = std::sin(theta);
        out += weights[3] * sine;
        if (weights[2] > 1e-6) {
            double triangle = sine;
            if (inc * 3 < .45) triangle -= std::sin(theta * 3) / 9;
            if (inc * 5 < .45) triangle += std::sin(theta * 5) / 25;
            out += weights[2] * triangle * (8 / (pi * pi));
        }
    }
    return out;
}

// The browser's monophonic detector port, with no added audio buffering.
// Acquiring a note still requires ~38 ms of observations. That response is
// intentionally NOT advertised as the plug-in's fixed zero-sample latency.
class GuitarSynth {
public:
    double voiceHz() const noexcept { return oscillatorFrequency * trackingRatio; }
private:
    double rate = 48000, analysisRate = 12000;
    int decimation = 4, minLag = 8, maxLag = 185, analysisLength = 443, ringSize = 512, ringMask = 511;
    int write = 0, collected = 0, decimationIndex = 0, hopRemaining = 128, voicedRemaining = 0, timeout = 2640, freshRemaining = 0;
    double holdTime = 0, heldEnvelope = 0;
    History ring;
    std::vector<double> analysis, difference, rawDifference;
    double low1 = 0, low2 = 0, low3 = 0, detectorCoefficient = .2;
    double frequency = 0, confidence = 0, candidateFrequency = 0, targetFrequency = 0, oscillatorFrequency = 0;
    int candidateCount = 0;
    bool pitchHistory = false, reference = false;
    double level = 0, env = 0, phase = 0, phase2 = .23, filter1 = 0, filter2 = 0;
    double attackLevel = 0, releaseLevel = 0, waveCoefficient = 0, transposeCoefficient = 0;
    double attack = 0, release = 0, glide = 0, ratio = 1, ratio2 = 1, trackingRatio = 1, trackingRatioTarget = 1;
    double mix = 0, mixTarget = 0, oscMix = .35, oscMixTarget = .35, filterCutoff = 2600, requestedCutoff = 2600, filterQ = .8, requestedQ = .8;
    double g = 0, a1 = 1, a2 = 0, a3 = 0;
    std::array<double, 4> weights {{1,0,0,0}}, weights2 {{0,0,0,1}};
    int wave = 0, wave2 = 3, filterCountdown = 0;
    bool enabled = false, vocal = false;
    int trackingChannel = 0, referenceChannel = 0;
    std::array<double, 2> trackingEnergy {}, referenceEnergy {};

    void resetTracking() noexcept {
        ring.reset(); write = collected = decimationIndex = 0; hopRemaining = 128;
        low1 = low2 = low3 = frequency = confidence = candidateFrequency = 0;
        voicedRemaining = freshRemaining = candidateCount = 0; heldEnvelope = 0; pitchHistory = false;
        trackingChannel = referenceChannel = 0; trackingEnergy = {}; referenceEnergy = {};
    }
    double fractionalError(int lag) noexcept {
        const double left = rawDifference[lag - 1], mid = rawDifference[lag], right = rawDifference[lag + 1];
        const double curvature = left - 2 * mid + right;
        const double offset = curvature > 1e-12 ? std::clamp(.5 * (left - right) / curvature, -.5, .5) : 0;
        const double period = lag + offset;
        const int integer = static_cast<int>(std::floor(period));
        const double f = period - integer;
        double error = 0, energy = 0;
        for (int i = 0; i < 256; ++i) {
            const double p0 = analysis[i + integer - 1], p1 = analysis[i + integer], p2 = analysis[i + integer + 1], p3 = analysis[i + integer + 2];
            const double delayed = p1 + .5 * f * (p2 - p0 + f * (2 * p0 - 5 * p1 + 4 * p2 - p3 + f * (3 * (p1 - p2) + p3 - p0)));
            const double original = analysis[i], delta = original - delayed;
            error += delta * delta; energy += original * original + delayed * delayed;
        }
        return energy > 1e-15 ? error / energy : 1;
    }
    void detect() noexcept {
        // A voice's unpitched consonants must not refresh the previous note.
        // The guitar product retains its original confidence and hold policy.
        if (vocal && holdTime == 0) voicedRemaining = 0;
        double energy = 0;
        const int start = (write - analysisLength) & ringMask;
        for (int i = 0; i < analysisLength; ++i) { const double x = ring.get((start + i) & ringMask); analysis[i] = x; energy += x * x; }
        if (energy / analysisLength < trackingFloor * trackingFloor) { confidence = 0; candidateCount = 0; return; }
        double sum = 0; difference[0] = 1;
        for (int lag = 1; lag <= maxLag + 1; ++lag) {
            double d = 0;
            for (int i = 0; i < 256; ++i) { const double delta = analysis[i] - analysis[i + lag]; d += delta * delta; }
            sum += d; rawDifference[lag] = d; difference[lag] = sum > 1e-15 ? d * lag / sum : 1;
        }
        int candidate = 0;
        for (int lag = minLag; lag <= maxLag; ++lag) {
            if (difference[lag] < (vocal ? .08 : .13)) { while (lag < maxLag && difference[lag + 1] < difference[lag]) ++lag; candidate = lag; break; }
        }
        if (!candidate) { confidence = 0; candidateCount = 0; return; }
        const int firstCandidate = candidate;
        for (int multiple = 2; multiple <= 3; ++multiple) {
            const int expected = firstCandidate * multiple;
            if (expected - 2 > maxLag) break;
            int best = std::max(minLag, expected - 2);
            for (int lag = best + 1; lag <= std::min(maxLag, expected + 2); ++lag) if (difference[lag] < difference[best]) best = lag;
            const double error = fractionalError(candidate);
            if (error > .012 && fractionalError(best) < error * .35) candidate = best;
        }
        const double left = rawDifference[candidate - 1], mid = rawDifference[candidate], right = rawDifference[candidate + 1];
        const double denominator = left - 2 * mid + right;
        const double correction = std::abs(denominator) > 1e-12 ? std::clamp(.5 * (left - right) / denominator, -.5, .5) : 0;
        const double f = analysisRate / (candidate + correction);
        confidence = std::max(0.0, 1 - difference[candidate]);
        if (!std::isfinite(f) || f < 65 || f > 1400 || confidence < (vocal ? .92 : .87)) return;
        const bool distant = pitchHistory && targetFrequency > 0 && std::abs(std::log2(f / targetFrequency)) > .42;
        if (distant) {
            if (candidateFrequency > 0 && std::abs(std::log2(f / candidateFrequency)) < .08) ++candidateCount;
            else candidateCount = 1;
            candidateFrequency = f; if (candidateCount < 2) return;
        } else candidateCount = 0;
        frequency = targetFrequency = f; pitchHistory = true;
        if (!oscillatorFrequency) oscillatorFrequency = f;
        voicedRemaining = timeout;
        freshRemaining = static_cast<int>(.018 * rate);
        heldEnvelope = std::max(env, std::min(.85, level * 1.15));
    }
public:
    void prepare(double sr, bool forVoice = false) {
        vocal = forVoice;
        rate = sr; decimation = std::max(1, static_cast<int>(std::floor(sr / 11025))); analysisRate = sr / decimation;
        minLag = std::max(2, static_cast<int>(std::floor(analysisRate / 1400)));
        maxLag = static_cast<int>(std::ceil(analysisRate / 65)); analysisLength = 256 + maxLag + 4;
        ringSize = 1; while (ringSize < analysisLength) ringSize *= 2; ringMask = ringSize - 1;
        ring.prepare(static_cast<std::size_t>(ringSize)); analysis.resize(analysisLength); difference.resize(maxLag + 2); rawDifference.resize(maxLag + 2);
        detectorCoefficient = 1 - std::exp(-tau * std::min(2100.0, analysisRate * .2) / rate);
        attackLevel = coefficient(.0015, rate); releaseLevel = coefficient(.018, rate);
        waveCoefficient = coefficient(.006, rate); transposeCoefficient = coefficient(.012, rate); timeout = static_cast<int>((vocal ? .018 : .055) * rate);
        reset();
    }
    void reset() noexcept {
        resetTracking(); level = env = targetFrequency = oscillatorFrequency = phase = filter1 = filter2 = 0; phase2 = .23;
        trackingRatio = trackingRatioTarget; filterCutoff = requestedCutoff; filterQ = requestedQ; filterCountdown = 0;
        mix = mixTarget; oscMix = oscMixTarget;
        weights = {}; weights2 = {}; weights[wave] = 1; weights2[wave2] = 1;
    }
    void parameters(const Values& values, int side, bool useReference, bool initial) noexcept {
        const auto at = [&](SideParameter p) noexcept { return static_cast<double>(values[sideIndex(side, p)]); };
        const bool nextEnabled = at(SynthEnabled) >= .5;
        if (!enabled && nextEnabled) resetTracking();
        enabled = nextEnabled;
        mixTarget = enabled ? at(SynthMix) : 0; oscMixTarget = at(SynthOscMix);
        wave = static_cast<int>(at(SynthWave)); wave2 = static_cast<int>(at(SynthWave2));
        ratio = std::pow(2.0, at(SynthOctave)); ratio2 = std::pow(2.0, at(SynthOctave2) + at(SynthDetune) / 1200);
        glide = coefficient(std::max(.001, at(SynthGlide)), rate); attack = coefficient(at(SynthAttack), rate); release = coefficient(at(SynthRelease), rate);
        requestedCutoff = std::min(at(SynthCutoff), rate * .4); requestedQ = at(SynthResonance);
        const double nextRatio = useReference && at(PitchEnabled) >= .5 ? std::pow(2.0, (at(PitchSemitones) + at(PitchCents) / 100) / 12) : 1;
        if (reference != useReference) {
            const double audible = oscillatorFrequency * trackingRatio;
            resetTracking(); reference = useReference; trackingRatio = nextRatio;
            oscillatorFrequency = targetFrequency = audible / nextRatio;
        }
        trackingRatioTarget = nextRatio;
        if (initial) { mix = mixTarget; oscMix = oscMixTarget; trackingRatio = nextRatio; }
    }
    void setReferenceRatio(double soundingRatio) noexcept {
        if (reference) trackingRatioTarget = soundingRatio;
    }
    void setVocalHold(double seconds) noexcept {
        if (!vocal) return;
        holdTime = bound(seconds, 0, 1);
        timeout = static_cast<int>((.018 + holdTime) * rate);
        voicedRemaining = std::min(voicedRemaining, timeout);
    }
    Stereo process(Stereo input, Stereo cleanReference) noexcept {
        if (!enabled && mix < 1e-7) return input;
        // Select by smoothed energy with hysteresis, not the larger sample on
        // every frame (which would splice two different stereo pitches).
        trackingEnergy[0] = follow(trackingEnergy[0], input.l * input.l, releaseLevel);
        trackingEnergy[1] = follow(trackingEnergy[1], input.r * input.r, releaseLevel);
        if (trackingEnergy[1 - trackingChannel] > 1.5 * trackingEnergy[trackingChannel]) trackingChannel = 1 - trackingChannel;
        const double x = trackingChannel == 0 ? input.l : input.r;
        double d = x;
        if (reference) {
            referenceEnergy[0] = follow(referenceEnergy[0], cleanReference.l * cleanReference.l, releaseLevel);
            referenceEnergy[1] = follow(referenceEnergy[1], cleanReference.r * cleanReference.r, releaseLevel);
            if (referenceEnergy[1 - referenceChannel] > 1.5 * referenceEnergy[referenceChannel]) referenceChannel = 1 - referenceChannel;
            d = referenceChannel == 0 ? cleanReference.l : cleanReference.r;
        }
        const double peak = std::abs(x);
        level = follow(level, peak, peak > level ? attackLevel : releaseLevel);
        low1 += detectorCoefficient * (d - low1); low2 += detectorCoefficient * (low1 - low2); low3 += detectorCoefficient * (low2 - low3);
        if (++decimationIndex >= decimation) {
            decimationIndex = 0; ring.set(write, low3); write = (write + 1) & ringMask; collected = std::min(analysisLength, collected + 1);
            if (--hopRemaining <= 0 && collected >= analysisLength) { hopRemaining = 128; detect(); }
        }
        if (voicedRemaining > 0) --voicedRemaining; else frequency = 0;
        if (freshRemaining > 0) --freshRemaining;
        const bool held = vocal && holdTime > 0 && voicedRemaining > 0 && freshRemaining == 0;
        const double targetEnv = held ? heldEnvelope : voicedRemaining > 0 && level > trackingFloor ? std::min(.85, level * 1.15) : 0;
        env = follow(env, targetEnv, targetEnv > env ? attack : release); if (env < 1e-7) env = 0;
        oscillatorFrequency = follow(oscillatorFrequency, targetFrequency, glide);
        trackingRatio = follow(trackingRatio, trackingRatioTarget, transposeCoefficient);
        const double sounding = oscillatorFrequency * trackingRatio;
        const double inc = std::clamp(sounding * ratio / rate, 1e-8, .4), inc2 = std::clamp(sounding * ratio2 / rate, 1e-8, .4);
        for (int i = 0; i < 4; ++i) { weights[i] = follow(weights[i], i == wave ? 1.0 : 0.0, waveCoefficient); weights2[i] = follow(weights2[i], i == wave2 ? 1.0 : 0.0, waveCoefficient); }
        oscMix = follow(oscMix, oscMixTarget, waveCoefficient); mix = follow(mix, mixTarget, waveCoefficient);
        const double excitation = (oscillator(phase, inc, weights) * (1 - oscMix) + oscillator(phase2, inc2, weights2) * oscMix) * env;
        phase += inc; phase2 += inc2; if (phase >= 1) --phase; if (phase2 >= 1) --phase2;
        if (--filterCountdown <= 0) {
            filterCountdown = 16; const double c = std::pow(transposeCoefficient, 16);
            filterCutoff = follow(filterCutoff, requestedCutoff, c); filterQ = follow(filterQ, requestedQ, c);
            g = std::tan(pi * filterCutoff / rate); a1 = 1 / (1 + g * (g + 1 / filterQ)); a2 = g * a1; a3 = g * a2;
        }
        const double v3 = excitation - filter2, v1 = a1 * filter1 + a2 * v3, v2 = filter2 + a2 * filter1 + a3 * v3;
        filter1 = bound(2 * v1 - filter1, -32, 32); filter2 = bound(2 * v2 - filter2, -32, 32);
        const double wet = std::tanh(finite(v2));
        return { input.l * (1 - mix) + wet * mix, input.r * (1 - mix) + wet * mix };
    }
    float getFrequency() const noexcept { return enabled ? static_cast<float>(frequency) : 0.f; }
    float getConfidence() const noexcept { return enabled ? static_cast<float>(confidence) : 0.f; }
};

// Monophonic correction observes the signal at the Pitch stage. It does not
// delay audio: Studio's existing spectral shifter owns the one fixed buffer.
// The cumulative-normalized difference detector follows the same in-repo
// approach used by GuitarSynth (YIN: de Cheveigne/Kawahara, JASA 2002), with
// preallocated analysis storage and stricter confidence for audio correction.
class PitchCorrection {
    double rate = 48000, analysisRate = 12000;
    int decimation = 4, minLag = 8, maxLag = 185, analysisLength = 443;
    int ringMask = 511, write = 0, collected = 0, decimationIndex = 0, hopRemaining = 128;
    History ring;
    std::vector<double> analysis, difference, rawDifference;
    double low1 = 0, low2 = 0, low3 = 0, detectorStep = .2, energyCoefficient = 0;
    std::array<double, 2> channelEnergy {};
    int trackingChannel = 0, candidateCount = 0, lockedNote = -1;
    double frequency = 0, confidence = 0, candidateFrequency = 0, previousFrequency = 0, detectedMidi = 0;
    double amount = 1, speed = .05, retuneCoefficient = 0, releaseCoefficient = 0, shift = 0, targetShift = 0, previousTranspose = 0;
    double hardness = 0;
    int heldSamples = 0;
    unsigned allowed = 4095;
    bool enabled = false, monitorEnabled = false, tracking = false, targetDirty = true;

    struct Opening {
        int note=-1, candidate=-1, count=0;
        double gap=0, peak=0, dwell=0, low=0, high=0;
        std::array<double,64> pitches{};
    } opening;
    int anchor=0;
    double window=.1;
    void observe() noexcept {
        auto& o=opening;
        const double dt=128/analysisRate;
        if(!hasPitch()) {
            o.candidate=-1; o.gap+=dt;
            if(o.gap>=.06) o={};
            return;
        }
        const double midi=detectedMidi;
        if(o.note>=0 && std::abs(midi-o.note)>6) o={};
        o.gap=0;
        double level=std::sqrt(channelEnergy[trackingChannel]);
        o.peak=std::max(o.peak,level);
        if(o.count*dt<window && o.count<64) {
            auto end=o.pitches.begin()+o.count++;
            auto where=std::upper_bound(o.pitches.begin(),end,midi);
            std::move_backward(where,end,end+1); *where=midi;
            o.note=nearestNote(.5*(o.pitches[(o.count-1)/2]+o.pitches[o.count/2]),false);
            return;
        }
        if(anchor==1) return;
        int next=nearestNote(midi,false);
        if(next==o.note || std::abs(midi-o.note)<.75 || std::abs(midi-next)>.35 || level<o.peak*.4) {
            o.candidate=-1; return;
        }
        if(next!=o.candidate || midi<o.high-.45 || midi>o.low+.45) {
            o.candidate=next; o.low=o.high=midi; o.dwell=0;
        }
        o.low=std::min(o.low,midi); o.high=std::max(o.high,midi); o.dwell+=dt;
        if(o.dwell>=.18) { o.note=next; o.candidate=-1; }
    }
    void resetDetector() noexcept {
        opening={};
        ring.reset(); write = collected = decimationIndex = 0; hopRemaining = 128;
        low1 = low2 = low3 = frequency = confidence = candidateFrequency = previousFrequency = 0;
        candidateCount = heldSamples = 0; lockedNote = -1; channelEnergy = {}; trackingChannel = 0; targetDirty = true;
    }
    double fractionalError(int lag) noexcept {
        const double left = rawDifference[lag - 1], mid = rawDifference[lag], right = rawDifference[lag + 1];
        const double curvature = left - 2 * mid + right;
        const double offset = curvature > 1e-12 ? std::clamp(.5 * (left - right) / curvature, -.5, .5) : 0;
        const double period = lag + offset;
        const int integer = static_cast<int>(std::floor(period));
        const double f = period - integer;
        double error = 0, energy = 0;
        for (int i = 0; i < 256; ++i) {
            const double p0 = analysis[i + integer - 1], p1 = analysis[i + integer], p2 = analysis[i + integer + 1], p3 = analysis[i + integer + 2];
            const double delayed = p1 + .5 * f * (p2 - p0 + f * (2 * p0 - 5 * p1 + 4 * p2 - p3 + f * (3 * (p1 - p2) + p3 - p0)));
            const double original = analysis[i], delta = original - delayed;
            error += delta * delta; energy += original * original + delayed * delayed;
        }
        return energy > 1e-15 ? error / energy : 1;
    }
    void detect() noexcept {
        double energy = 0;
        const int start = (write - analysisLength) & ringMask;
        for (int i = 0; i < analysisLength; ++i) {
            const double x = ring.get((start + i) & ringMask); analysis[i] = x; energy += x * x;
        }
        frequency = confidence = 0; targetDirty = true;
        if (energy / analysisLength < trackingFloor * trackingFloor) { candidateCount = 0; return; }
        double sum = 0; difference[0] = 1;
        for (int lag = 1; lag <= maxLag + 1; ++lag) {
            double d = 0;
            for (int i = 0; i < 256; ++i) { const double delta = analysis[i] - analysis[i + lag]; d += delta * delta; }
            sum += d; rawDifference[lag] = d; difference[lag] = sum > 1e-15 ? d * lag / sum : 1;
        }
        int candidate = 0;
        for (int lag = minLag; lag <= maxLag; ++lag) {
            if (difference[lag] < .08) {
                while (lag < maxLag && difference[lag + 1] < difference[lag]) ++lag;
                candidate = lag; break;
            }
        }
        if (!candidate) { candidateCount = 0; return; }
        const int firstCandidate = candidate;
        for (int multiple = 2; multiple <= 3; ++multiple) {
            const int expected = firstCandidate * multiple;
            if (expected - 2 > maxLag) break;
            int best = std::max(minLag, expected - 2);
            for (int lag = best + 1; lag <= std::min(maxLag, expected + 2); ++lag)
                if (difference[lag] < difference[best]) best = lag;
            const double error = fractionalError(candidate);
            if (error > .012 && fractionalError(best) < error * .35) candidate = best;
        }
        const double left = rawDifference[candidate - 1], mid = rawDifference[candidate], right = rawDifference[candidate + 1];
        const double denominator = left - 2 * mid + right;
        const double offset = std::abs(denominator) > 1e-12 ? std::clamp(.5 * (left - right) / denominator, -.5, .5) : 0;
        const double next = analysisRate / (candidate + offset), certainty = std::max(0.0, 1 - difference[candidate]);
        if (!std::isfinite(next) || next < 65 || next > 1400 || certainty < .92) return;
        if (previousFrequency > 0 && std::abs(std::log2(next / previousFrequency)) > .42) {
            if (candidateFrequency > 0 && std::abs(std::log2(next / candidateFrequency)) < .08) ++candidateCount;
            else candidateCount = 1;
            candidateFrequency = next;
            if (candidateCount < 2) return;
        } else candidateCount = 0;
        frequency = previousFrequency = next; confidence = certainty; detectedMidi = 69 + 12 * std::log2(frequency / 440);
    }
    bool allowedNote(int note) const noexcept {
        const int pitchClass = ((note % 12) + 12) % 12;
        return (allowed & (1u << static_cast<unsigned>(pitchClass))) != 0;
    }
    int nearestNote(double midi, bool sticky=true) const noexcept {
        const int base = static_cast<int>(std::floor(midi));
        int best = base; double distance = std::numeric_limits<double>::infinity();
        // One octave in each direction covers every nonempty pitch-class mask.
        // Ascending iteration deliberately chooses the lower note at an exact tie.
        for (int note = base - 12; note <= base + 12; ++note) {
            if (!allowedNote(note)) continue;
            const double candidate = std::abs(midi - note);
            if (candidate < distance - 1e-9) { best = note; distance = candidate; }
        }
        if (lockedNote >= 0 && allowedNote(lockedNote)
            && sticky && std::abs(midi - lockedNote) <= distance + .08 + .32 * hardness) return lockedNote;
        return best;
    }
public:
    void prepare(double sr) {
        rate = sr; decimation = std::max(1, static_cast<int>(std::floor(sr / 11025))); analysisRate = sr / decimation;
        minLag = std::max(2, static_cast<int>(std::floor(analysisRate / 1400)));
        maxLag = static_cast<int>(std::ceil(analysisRate / 65)); analysisLength = 256 + maxLag + 4;
        int ringSize = 1; while (ringSize < analysisLength) ringSize *= 2; ringMask = ringSize - 1;
        ring.prepare(static_cast<std::size_t>(ringSize)); analysis.resize(analysisLength);
        difference.resize(maxLag + 2); rawDifference.resize(maxLag + 2);
        detectorStep = 1 - std::exp(-tau * std::min(2100.0, analysisRate * .2) / rate);
        energyCoefficient = coefficient(.018, rate); releaseCoefficient = coefficient(.012, rate);
        retuneCoefficient = coefficient(speed, rate); reset();
    }
    void reset() noexcept { resetDetector(); shift = targetShift = 0; tracking = armed() || monitorEnabled; }
    void setMonitorEnabled(bool value) noexcept {
        if (monitorEnabled == value) return;
        monitorEnabled = value;
        // Closing the keyboard must not disturb correction that is still audible.
        if (!armed() && !monitorEnabled) { resetDetector(); tracking = false; targetShift = 0; }
    }
    void setAnchor(int mode, double seconds) noexcept {
        if(mode!=anchor || seconds!=window) { opening={}; targetDirty=true; }
        anchor=mode; window=seconds;
    }
    void setHardness(double value) noexcept {
        hardness = bound(value, 0, 1);
        heldSamples = std::min(heldSamples, static_cast<int>(.035 * hardness * rate));
    }
    void parameters(const Values& values, int side, bool initial) noexcept {
        const bool previousEnabled = enabled; const double previousAmount = amount; const unsigned previousAllowed = allowed;
        enabled = values[correctionIndex(side, CorrectionEnabled)] >= .5f;
        amount = values[correctionIndex(side, CorrectionAmount)]; speed = values[correctionIndex(side, CorrectionSpeed)];
        allowed = 0;
        for (int note = 0; note < 12; ++note)
            if (values[correctionNoteIndex(side, note)] >= .5f) allowed |= 1u << static_cast<unsigned>(note);
        retuneCoefficient = coefficient(speed * (1 - hardness) * (1 - hardness) + .0005 * hardness, rate);
        if (previousEnabled != enabled || previousAmount != amount || previousAllowed != allowed) targetDirty = true;
        if (previousAllowed != allowed || !armed()) opening={};
        if (initial) { resetDetector(); shift = 0; }
        if (!armed() || (lockedNote >= 0 && !allowedNote(lockedNote))) { lockedNote = -1; heldSamples = 0; }
    }
    bool armed() const noexcept { return enabled && amount > 1e-8 && allowed != 0; }
    bool hasPitch() const noexcept { return armed() && frequency > 0 && confidence >= .92; }
    bool hasCorrection() const noexcept { return hasPitch() || (armed() && heldSamples > 0 && lockedNote >= 0); }
    PitchReading reading() const noexcept {
        if (!tracking || frequency <= 0 || confidence < .92) return {};
        return { static_cast<float>(frequency), static_cast<float>(confidence), hasPitch() ? lockedNote : -1 };
    }
    double process(Stereo input, double transposeSemitones) noexcept {
        const bool nowTracking = armed() || monitorEnabled;
        if (nowTracking != tracking) resetDetector();
        tracking = nowTracking;
        if (!tracking) { shift = follow(shift, 0, releaseCoefficient); if (std::abs(shift) < 1e-9) shift = 0; return shift; }
        channelEnergy[0] = follow(channelEnergy[0], input.l * input.l, energyCoefficient);
        channelEnergy[1] = follow(channelEnergy[1], input.r * input.r, energyCoefficient);
        if (channelEnergy[1 - trackingChannel] > 1.5 * channelEnergy[trackingChannel]) trackingChannel = 1 - trackingChannel;
        const double inputSample = trackingChannel == 0 ? input.l : input.r;
        low1 += detectorStep * (inputSample - low1); low2 += detectorStep * (low1 - low2); low3 += detectorStep * (low2 - low3);
        if (++decimationIndex >= decimation) {
            decimationIndex = 0; ring.set(write, low3); write = (write + 1) & ringMask; collected = std::min(analysisLength, collected + 1);
            if (--hopRemaining <= 0 && collected >= analysisLength) { hopRemaining = 128; detect(); if(anchor && armed()) observe(); }
        }
        if (hasPitch()) heldSamples = static_cast<int>(.035 * hardness * rate);
        else if (heldSamples > 0) --heldSamples;
        if (targetDirty || previousTranspose != transposeSemitones || (!hasPitch() && heldSamples == 0 && lockedNote >= 0)) {
            targetDirty = false;
            if (previousTranspose != transposeSemitones) heldSamples = 0;
            previousTranspose = transposeSemitones;
            if (hasPitch()) {
                const double midi = detectedMidi + transposeSemitones;
                lockedNote = anchor && opening.note>=0 ? opening.note : nearestNote(midi);
                // A one-note mask is at most half an octave away. The extra
                // margin accommodates the boundary hysteresis above.
                targetShift = std::clamp(static_cast<double>(lockedNote) - midi, -6.08 - .32 * hardness, 6.08 + .32 * hardness) * amount;
            } else if (!hasCorrection()) { lockedNote = -1; targetShift = 0; }
        }
        shift = follow(shift, targetShift, hasCorrection() ? retuneCoefficient : releaseCoefficient);
        if (std::abs(shift - targetShift) < 1e-9) shift = targetShift;
        return shift;
    }
};

// Studio-only spectral pitch pedal. A dry sample always traverses exactly N
// samples, including disabled, neutral and zero-mix states. Thus no automation
// can change host-reported delay. Active transposition is a phase-vocoder
// reconstruction, so transients smear around that nominal timestamp: this is
// not a claim that the shifted waveform is a pure N-sample delayed waveform.
class PitchPedal {
    friend struct VocalSpectrum;
    struct Channel {
        History input, output, previousPhase, phase, phaseValidity;
        std::vector<double> real, imaginary, magnitude, frequency, seedMagnitude, seedPhase;
        double peak = 0;
        void prepare(int n) {
            input.prepare(n); output.prepare(2 * n); previousPhase.prepare(n / 2 + 1); phase.prepare(n / 2 + 1); phaseValidity.prepare(n / 2 + 1);
            real.resize(n); imaginary.resize(n); magnitude.resize(n / 2 + 1); frequency.resize(n / 2 + 1); seedMagnitude.resize(n / 2 + 1); seedPhase.resize(n / 2 + 1);
        }
        void resetSpectrum() noexcept { output.reset(); previousPhase.reset(); phase.reset(); phaseValidity.reset(); peak = 0; }
        void reset() noexcept { input.reset(); resetSpectrum(); }
    };
    std::array<Channel, 2> channels;
    PitchCorrection correction;
    std::vector<double> window, cosine, sine;
    std::vector<int> reverse;
    double rate = 48000, ratio = 1, targetRatio = 1, ratioStep = 0, mix = 0, targetMix = 0, mixStep = 0, activation = 0, activationStep = 0;
    double manualSemitones = 0, manualRatio = 1, processedMix = 1;
    int size = 2048, half = 1024, hop = 256, inMask = 2047, outMask = 4095, write = 0, read = 0, hopRemaining = 256, warmRemaining = 0;
    bool active = false, initialized = false, manualActive = false;
    void fft(std::vector<double>& real, std::vector<double>& imag, bool inverse = false) noexcept {
        for (int i = 0; i < size; ++i) { const int j = reverse[i]; if (j > i) { std::swap(real[i], real[j]); std::swap(imag[i], imag[j]); } }
        for (int width = 2; width <= size; width *= 2) {
            const int h = width / 2, stride = size / width;
            for (int start = 0; start < size; start += width) for (int i = 0; i < h; ++i) {
                const int a = start + i, b = a + h, twiddle = i * stride;
                const double c = cosine[twiddle], s = inverse ? sine[twiddle] : -sine[twiddle];
                const double r = real[b] * c - imag[b] * s, m = real[b] * s + imag[b] * c;
                real[b] = real[a] - r; imag[b] = imag[a] - m; real[a] += r; imag[a] += m;
            }
        }
        if (inverse) for (int i = 0; i < size; ++i) { real[i] /= size; imag[i] /= size; }
    }
    void addFrame(Channel& channel, const std::vector<double>& samples) noexcept {
        for (int i = 0; i < size; ++i) channel.output.add((read + i + 1) & outMask, samples[i] * window[i] / 3);
    }
    void render(Channel& c) noexcept {
        for (int i = 0; i < size; ++i) { c.real[i] = c.input.get((write + i) & inMask) * window[i]; c.imaginary[i] = 0; }
        fft(c.real, c.imaginary);
        std::fill(c.magnitude.begin(), c.magnitude.end(), 0); std::fill(c.frequency.begin(), c.frequency.end(), 0); std::fill(c.seedMagnitude.begin(), c.seedMagnitude.end(), 0);
        const double binAngle = tau / size, expectedStep = tau * hop / size, dc = c.real[0];
        for (int bin = 1; bin < half; ++bin) {
            const double amplitude = std::hypot(c.real[bin], c.imaginary[bin]), angle = std::atan2(c.imaginary[bin], c.real[bin]);
            double deviation = angle - c.previousPhase.get(bin) - bin * expectedStep;
            c.previousPhase.set(bin, angle); deviation -= tau * std::round(deviation / tau);
            const double angularFrequency = bin * binAngle + deviation / hop;
            const int destination = std::max(1, static_cast<int>(std::floor(bin * ratio)));
            if (destination >= half || angularFrequency * ratio >= pi || amplitude < 1e-12) continue;
            c.magnitude[destination] += amplitude; c.frequency[destination] += amplitude * angularFrequency * ratio;
            if (amplitude > c.seedMagnitude[destination]) { c.seedMagnitude[destination] = amplitude; c.seedPhase[destination] = angle; }
        }
        std::fill(c.real.begin(), c.real.end(), 0); std::fill(c.imaginary.begin(), c.imaginary.end(), 0); c.real[0] = dc;
        for (int bin = 1; bin < half; ++bin) {
            if (c.magnitude[bin] < 1e-9) { c.phaseValidity.set(bin, 0); continue; }
            double p = c.phaseValidity.get(bin) == 0 ? c.seedPhase[bin] : c.phase.get(bin) + hop * c.frequency[bin] / c.magnitude[bin];
            c.phaseValidity.set(bin, 1); p -= tau * std::round(p / tau); c.phase.set(bin, p);
            c.real[bin] = c.magnitude[bin] * std::cos(p); c.imaginary[bin] = c.magnitude[bin] * std::sin(p);
            c.real[size - bin] = c.real[bin]; c.imaginary[size - bin] = -c.imaginary[bin];
        }
        fft(c.real, c.imaginary, true); addFrame(c, c.real);
    }
public:
    void prepare(double sr) {
        rate = sr; size = std::clamp(1 << static_cast<int>(std::round(std::log2(2048 * rate / 48000))), 512, 8192);
        half = size / 2; hop = size / 8; inMask = size - 1; outMask = size * 2 - 1;
        window.resize(size); reverse.resize(size); cosine.resize(half); sine.resize(half);
        const int bits = static_cast<int>(std::round(std::log2(size)));
        for (int i = 0; i < size; ++i) { window[i] = .5 - .5 * std::cos(tau * i / size); int source = i, reversed = 0; for (int bit = 0; bit < bits; ++bit) { reversed = reversed * 2 + (source & 1); source >>= 1; } reverse[i] = reversed; }
        for (int i = 0; i < half; ++i) { cosine[i] = std::cos(tau * i / size); sine[i] = std::sin(tau * i / size); }
        for (auto& channel : channels) channel.prepare(size);
        correction.prepare(sr);
        ratioStep = 1 - coefficient(.012, rate); mixStep = 1 - coefficient(.008, rate); activationStep = 1 / std::max(1.0, std::round(rate * .006));
        reset();
    }
    void reset() noexcept { for (auto& c : channels) c.reset(); correction.reset(); write = read = 0; hopRemaining = hop; warmRemaining = 0; activation = 0; active = initialized = false; mix = targetMix; ratio = targetRatio; }
    int latency() const noexcept { return size; }
    bool correctionArmed() const noexcept { return correction.armed(); }
    void setAnchor(int mode, double seconds) noexcept { correction.setAnchor(mode, seconds); }
    void setVocalHardness(double value) noexcept {
        const auto h = bound(value, 0, 1);
        correction.setHardness(h);
        ratioStep = 1 - coefficient(.012 * (1 - h) * (1 - h) + .0005 * h, rate);
        mixStep = 1 - coefficient(.008 * (1 - h) + .002 * h, rate);
    }
    void setMonitorEnabled(bool enabled) noexcept { correction.setMonitorEnabled(enabled); }
    PitchReading reading() const noexcept {
        auto result = correction.reading();
        if (processedMix <= 1e-7) result.targetNote = -1;
        return result;
    }
    double soundingRatio() const noexcept { return ratio; }
    void parameters(const Values& v, int side, bool initial) noexcept {
        correction.parameters(v, side, initial);
        manualSemitones = v[sideIndex(side, PitchEnabled)] >= .5f ? v[sideIndex(side, PitchSemitones)] + v[sideIndex(side, PitchCents)] / 100 : 0;
        manualRatio = std::pow(2.0, manualSemitones / 12);
        manualActive = std::abs(manualSemitones) >= 1e-8;
        processedMix = v[sideIndex(side, PitchMix)];
        targetRatio = manualRatio;
        targetMix = manualActive || correction.hasCorrection() ? processedMix : 0;
        if (initial || !initialized) { ratio = targetRatio; mix = targetMix; initialized = true; }
    }
    Stereo process(Stereo input) noexcept {
        const Stereo dry { channels[0].input.get(write), channels[1].input.get(write) };
        channels[0].input.set(write, input.l); channels[1].input.set(write, input.r);
        const double shift = correction.process(input, manualSemitones);
        targetRatio = shift == 0 ? manualRatio : std::pow(2.0, (manualSemitones + shift) / 12);
        targetMix = manualActive || correction.hasCorrection() ? processedMix : 0;
        ratio += ratioStep * (targetRatio - ratio); mix += mixStep * (targetMix - mix);
        if (std::abs(ratio - targetRatio) < 1e-12) ratio = targetRatio;
        if (std::abs(mix - targetMix) < 1e-7) mix = targetMix;
        // Prime the existing spectral window while the detector is acquiring
        // a note; there is no second latency buffer or block-size dependency.
        const bool needsSpectrum = mix > 1e-7 || (correction.armed() && processedMix > 1e-7);
        if (needsSpectrum && !active) { active = true; hopRemaining = hop; warmRemaining = size + hop; activation = 0; for (auto& c : channels) c.resetSpectrum(); }
        if (active && !needsSpectrum) { active = false; activation = 0; }
        channels[0].peak = std::max(channels[0].peak, std::abs(input.l)); channels[1].peak = std::max(channels[1].peak, std::abs(input.r));
        if (active) { if (warmRemaining > 0) --warmRemaining; else activation = std::min(1.0, activation + activationStep); }
        const double amount = active ? mix * activation : 0;
        Stereo result { dry.l * (1 - amount) + std::clamp(channels[0].output.get(read), -channels[0].peak, channels[0].peak) * amount,
                        dry.r * (1 - amount) + std::clamp(channels[1].output.get(read), -channels[1].peak, channels[1].peak) * amount };
        channels[0].output.set(read, 0); channels[1].output.set(read, 0);
        write = (write + 1) & inMask;
        if (active && --hopRemaining == 0) {
            hopRemaining = hop; bool mono = true;
            for (int i = 0; i < size; ++i) if (channels[0].input.get(i) != channels[1].input.get(i)) { mono = false; break; }
            render(channels[0]);
            if (mono) {
                addFrame(channels[1], channels[0].real);
                for (int i = 0; i <= half; ++i) { channels[1].previousPhase.set(i, channels[0].previousPhase.get(i)); channels[1].phase.set(i, channels[0].phase.get(i)); channels[1].phaseValidity.set(i, channels[0].phaseValidity.get(i)); }
            } else render(channels[1]);
        }
        read = (read + 1) & outMask;
        return result;
    }
};

class Echo {
    std::array<History, 2> lines;
    std::size_t write = 0, length = 1;
    Biquad filter;
    double rate = 48000, delaySamples = 14880, delayTarget = 14880, mix = 0, mixTarget = 0, feedback = 0, feedbackTarget = 0, smooth = 0, timeSmooth = 0;
public:
    void prepare(double sr) { rate = sr; length = static_cast<std::size_t>(std::ceil(sr * 3.1)) + 2; for (auto& l : lines) l.prepare(length); filter.lowpass(3400, .707, rate); smooth = coefficient(.012, rate); timeSmooth = coefficient(.060, rate); reset(); }
    void reset() noexcept { for (auto& l : lines) l.reset(); filter.reset(); write = 0; delaySamples = delayTarget; mix = mixTarget; feedback = feedbackTarget; }
    void parameters(const Values& v, int side, double bpm, bool initial) noexcept {
        double seconds = v[sideIndex(side, DelayTime)];
        if (v[sideIndex(side, DelaySync)] >= .5 && std::isfinite(bpm) && bpm >= 20 && bpm <= 400) {
            const auto d = static_cast<std::size_t>(std::clamp(static_cast<int>(v[sideIndex(side, DelayDivision)]), 0, 5));
            seconds = delayDivisions[d] * 60 / bpm;
        }
        delayTarget = std::clamp(seconds, .04, 3.0) * rate; mixTarget = v[sideIndex(side, DelayMix)]; feedbackTarget = v[sideIndex(side, DelayFeedback)];
        if (initial) { delaySamples = delayTarget; mix = mixTarget; feedback = feedbackTarget; }
    }
    Stereo process(Stereo input) noexcept {
        delaySamples = follow(delaySamples, delayTarget, timeSmooth); mix = follow(mix, mixTarget, smooth); feedback = follow(feedback, feedbackTarget, smooth);
        double pos = static_cast<double>(write) - delaySamples; if (pos < 0) pos += static_cast<double>(length);
        const auto a = static_cast<std::size_t>(pos), b = (a + 1) % length; const double fraction = pos - static_cast<double>(a);
        Stereo delayed { lines[0].get(a) + fraction * (lines[0].get(b) - lines[0].get(a)), lines[1].get(a) + fraction * (lines[1].get(b) - lines[1].get(a)) };
        delayed = filter.process(delayed);
        lines[0].set(write, bound(input.l + delayed.l * feedback, -32, 32)); lines[1].set(write, bound(input.r + delayed.r * feedback, -32, 32));
        write = (write + 1) % length;
        return input + delayed * mix;
    }
};

// Causal stereo room: four damped combs and two diffusion allpasses/channel.
// This native room intentionally differs from the browser's normalized random
// convolution impulse; no claim of sample-for-sample Web Audio parity is made.
class Room {
    struct Delay { History line; std::size_t write = 0; double low = 0; void prepare(int n) { line.prepare(static_cast<std::size_t>(n)); } void reset() noexcept { line.reset(); write = 0; low = 0; } };
    std::array<std::array<Delay, 4>, 2> combs;
    std::array<std::array<Delay, 2>, 2> allpasses;
    double mix = 0, target = 0, smoothing = 0;
public:
    void prepare(double sr) {
        constexpr std::array<int, 4> lengths {{1557,1617,1491,1422}};
        constexpr std::array<int, 2> diffusion {{225,556}};
        for (int ch = 0; ch < 2; ++ch) { for (int c = 0; c < 4; ++c) combs[ch][c].prepare(std::max(1, static_cast<int>((lengths[c] + ch * 23) * sr / 44100))); for (int a = 0; a < 2; ++a) allpasses[ch][a].prepare(std::max(1, static_cast<int>((diffusion[a] + ch * 23) * sr / 44100))); }
        smoothing = coefficient(.012, sr); reset();
    }
    void reset() noexcept { for (auto& channel : combs) for (auto& d : channel) d.reset(); for (auto& channel : allpasses) for (auto& d : channel) d.reset(); mix = target; }
    void parameters(const Values& v, int side, bool initial) noexcept { target = v[sideIndex(side, ReverbMix)]; if (initial) mix = target; }
    Stereo process(Stereo input) noexcept {
        mix = follow(mix, target, smoothing); Stereo out = input;
        for (int ch = 0; ch < 2; ++ch) {
            const double source = ch == 0 ? input.l : input.r;
            double sum = 0;
            for (auto& c : combs[ch]) { const double delayed = c.line.get(c.write); c.low = .32 * delayed + .68 * c.low; c.line.set(c.write, source * .23 + c.low * .77); c.write = (c.write + 1) % c.line.size(); sum += delayed; }
            for (auto& d : allpasses[ch]) { const double delayed = d.line.get(d.write); const double x = sum; sum = delayed - x * .5; d.line.set(d.write, x + delayed * .5); d.write = (d.write + 1) % d.line.size(); }
            if (ch == 0) out.l += sum * mix; else out.r += sum * mix;
        }
        return out;
    }
};

class Chain {
    NoiseGate gate;
    Compressor compressor;
    GuitarSynth synth;
    PitchPedal pitch;
    Echo delay;
    Room reverb;
    Biquad hp, lp;
    Mode mode = Mode::Live;
    Order order = defaultOrder;
    double rate = 48000, drive = 0, driveTarget = 0, cutoff = 3900, cutoffTarget = 3900, trim = .82, trimTarget = .82, smoothing = 0;
    int filterCountdown = 0;
    bool correctedReference = false;
public:
    void prepare(double sr, Mode m) { rate = sr; mode = m; gate.prepare(sr); compressor.prepare(sr); synth.prepare(sr); if (mode == Mode::Studio) pitch.prepare(sr); delay.prepare(sr); reverb.prepare(sr); hp.highpass(45, .707, rate); smoothing = coefficient(.012, rate); reset(); }
    void reset() noexcept { gate.reset(); compressor.reset(); synth.reset(); if (mode == Mode::Studio) pitch.reset(); delay.reset(); reverb.reset(); hp.reset(); lp.reset(); drive = driveTarget; cutoff = cutoffTarget; trim = trimTarget; filterCountdown = 0; }
    void parameters(const Values& v, int side, const Order& o, double bpm, bool initial) noexcept {
        order = o; gate.parameters(v, initial); compressor.parameters(v, initial);
        const auto position = [&](Stage stage) noexcept { return static_cast<int>(std::find(o.begin(), o.end(), stage) - o.begin()); };
        const bool earlierTails = (v[sideIndex(side, DelayMix)] > 0 && position(Stage::Delay) < position(Stage::Synth)) || (v[sideIndex(side, ReverbMix)] > 0 && position(Stage::Reverb) < position(Stage::Synth));
        if (mode == Mode::Studio) pitch.parameters(v, side, initial);
        const bool cleanRef = mode == Mode::Studio && (v[sideIndex(side, PitchEnabled)] >= .5 || pitch.correctionArmed()) && v[sideIndex(side, PitchMix)] >= 1 - 1e-6 && position(Stage::Pitch) < position(Stage::Synth) && !earlierTails;
        correctedReference = cleanRef && pitch.correctionArmed();
        synth.parameters(v, side, cleanRef, initial);
        delay.parameters(v, side, bpm, initial); reverb.parameters(v, side, initial);
        driveTarget = v[sideIndex(side, Drive)]; cutoffTarget = v[sideIndex(side, ToneCutoff)];
        trimTarget = .82 / (1 + v[sideIndex(side, DelayMix)] * .5 + v[sideIndex(side, ReverbMix)] * .3);
        if (initial) { drive = driveTarget; cutoff = cutoffTarget; trim = trimTarget; }
    }
    Stereo process(Stereo input) noexcept {
        Stereo x = input; drive = follow(drive, driveTarget, smoothing); trim = follow(trim, trimTarget, smoothing);
        if (--filterCountdown <= 0) { filterCountdown = 16; cutoff = follow(cutoff, cutoffTarget, std::pow(smoothing, 16)); lp.lowpass(cutoff, .55, rate); }
        for (const auto stage : order) {
            switch (stage) {
                case Stage::Gate: x = gate.process(x); break;
                case Stage::Compressor: x = compressor.process(x); break;
                case Stage::Synth:
                    if (correctedReference) synth.setReferenceRatio(pitch.soundingRatio());
                    x = synth.process(x, input); break;
                case Stage::Pitch: if (mode == Mode::Studio) x = pitch.process(x); break;
                case Stage::Drive: {
                    const double amount = std::min(1.0, drive * 3.4), gain = 1 + drive * 13, compensation = .60 / std::sqrt(1 + drive * 3);
                    x = { x.l * (1 - amount) + std::tanh(x.l * gain) * compensation * amount, x.r * (1 - amount) + std::tanh(x.r * gain) * compensation * amount };
                    break;
                }
                case Stage::Filter: x = lp.process(hp.process(x)); break;
                case Stage::Delay: x = delay.process(x); break;
                case Stage::Reverb: x = reverb.process(x); break;
            }
        }
        return x * trim;
    }
    int latency() const noexcept { return mode == Mode::Studio ? pitch.latency() : 0; }
    float frequency() const noexcept { return synth.getFrequency(); }
    float confidence() const noexcept { return synth.getConfidence(); }
    void setPitchMonitorEnabled(bool enabled) noexcept { pitch.setMonitorEnabled(mode == Mode::Studio && enabled); }
    PitchReading pitchReading() const noexcept { return mode == Mode::Studio ? pitch.reading() : PitchReading {}; }
};

struct Bank {
    std::array<Chain, 2> chains;
    Snapshot snapshot;
    double morph = .25, morphCoefficient = 0;
    void prepare(double sr, Mode mode) { for (auto& c : chains) c.prepare(sr, mode); morphCoefficient = coefficient(.018, sr); snapshot = { defaultValues(), defaultOrder }; reset(); }
    double targetMorph() const noexcept { return snapshot.values[ToneMode] < .5f ? 0.0 : snapshot.values[Morph]; }
    void reset() noexcept { for (auto& c : chains) c.reset(); morph = targetMorph(); }
    void parameters(double bpm, bool initial = false) noexcept { for (int i = 0; i < 2; ++i) chains[i].parameters(snapshot.values, i, snapshot.order, bpm, initial); }
    Stereo process(Stereo input) noexcept { morph = follow(morph, targetMorph(), morphCoefficient); const auto a = chains[0].process(input), b = chains[1].process(input); return a * (1 - morph) + b * morph; }
};
#include "VocalSpectrum.inc"
} // namespace

struct Engine::Impl {
    double rate = 48000;
    Mode mode = Mode::Live;
    bool prepared = false, firstProcess = true;
    std::array<Bank, 2> banks;
    std::array<bool, 2> pitchMonitorEnabled {};
    int active = 0, fadeRemaining = 0, fadeLength = 576, warmRemaining = 0;
    Snapshot pendingSnapshot;
    bool hasPendingSnapshot = false;
    std::array<History, 2> dryDelay;
    std::size_t dryWrite = 0;
    int latency = 0;
    double bypass = 0, output = .6, bypassCoefficient = 0, outputCoefficient = 0, bpm = 0;
    void beginSnapshot(const Snapshot& requested) noexcept {
        const int next = 1 - active;
        banks[next].snapshot = requested;
        for (std::size_t i = 0; i < parameterCount; ++i) banks[next].snapshot.values[i] = sanitizeValue(i, requested.values[i]);
        if (!validOrder(requested.order)) banks[next].snapshot.order = defaultOrder;
        banks[next].parameters(bpm, true); banks[next].reset();
        active = next; fadeRemaining = fadeLength;
        // A fresh Studio path must first collect its fixed delay history while
        // the outgoing bank remains audible. A downstream synth additionally
        // needs note observations; the wrapper reports only the fixed delay.
        warmRemaining = latency;
        const auto& o = banks[next].snapshot.order;
        const bool pitchBeforeSynth = std::find(o.begin(), o.end(), Stage::Pitch) < std::find(o.begin(), o.end(), Stage::Synth);
        if (mode == Mode::Studio && pitchBeforeSynth && (banks[next].snapshot.values[sideIndex(0, SynthEnabled)] >= .5f || banks[next].snapshot.values[sideIndex(1, SynthEnabled)] >= .5f))
            warmRemaining += static_cast<int>(std::ceil(.050 * rate));
    }
};

Engine::Engine() : impl(new Impl) {}
Engine::~Engine() = default;
void Engine::prepare(double sr, int maximumBlockSize, Mode mode) {
    (void) maximumBlockSize; // Processing is sample-streaming; no block-size assumption.
    impl->rate = std::isfinite(sr) ? std::clamp(sr, 8000.0, 192000.0) : 48000;
    impl->mode = mode;
    for (auto& bank : impl->banks) {
        bank.prepare(impl->rate, mode);
        for (int side = 0; side < 2; ++side) bank.chains[side].setPitchMonitorEnabled(impl->pitchMonitorEnabled[side]);
    }
    impl->latency = impl->banks[0].chains[0].latency();
    for (auto& d : impl->dryDelay) d.prepare(static_cast<std::size_t>(std::max(1, impl->latency)));
    impl->fadeLength = std::max(1, static_cast<int>(std::round(.012 * impl->rate)));
    impl->bypassCoefficient = coefficient(.004, impl->rate); // About 12 ms to 95%.
    impl->outputCoefficient = coefficient(.012, impl->rate);
    impl->prepared = true; reset();
}
void Engine::reset() noexcept {
    for (auto& b : impl->banks) { b.parameters(impl->bpm, true); b.reset(); }
    for (auto& d : impl->dryDelay) d.reset();
    impl->dryWrite = 0; impl->fadeRemaining = 0; impl->warmRemaining = 0; impl->hasPendingSnapshot = false;
    impl->firstProcess = true;
    impl->bypass = impl->banks[impl->active].snapshot.values[EffectsBypass]; impl->output = impl->banks[impl->active].snapshot.values[OutputGain];
}
void Engine::setParameters(const Values& values) noexcept {
    // Once a newer recall is queued, following host/UI values belong to that
    // recall. Do not morph the currently fading bank into the pending sound.
    auto& stored = impl->hasPendingSnapshot ? impl->pendingSnapshot.values : impl->banks[impl->active].snapshot.values;
    for (std::size_t i = 0; i < parameterCount; ++i) stored[i] = sanitizeValue(i, values[i]);
}
void Engine::setOrder(const Order& order) noexcept {
    const Snapshot& current = impl->hasPendingSnapshot ? impl->pendingSnapshot : impl->banks[impl->active].snapshot;
    if (!validOrder(order) || order == current.order) return;
    Snapshot snapshot = current; snapshot.order = order; applySnapshot(snapshot);
}
void Engine::applySnapshot(const Snapshot& snapshot) noexcept {
    if (!impl->prepared) { impl->banks[impl->active].snapshot = snapshot; return; }
    if (impl->fadeRemaining > 0) { impl->pendingSnapshot = snapshot; impl->hasPendingSnapshot = true; }
    else impl->beginSnapshot(snapshot);
}
void Engine::process(float* const* channels, int numChannels, int numSamples, double bpm) noexcept {
    if (numChannels <= 0 || numSamples <= 0 || channels == nullptr || channels[0] == nullptr) return;
    if (!impl->prepared) return;
    impl->bpm = std::isfinite(bpm) && bpm > 0 ? bpm : 0;
    // The first audio block supplies the actual host tempo (or unavailable=0).
    // Initialize its tap directly; later tempo changes retain smooth movement.
    impl->banks[impl->active].parameters(impl->bpm, impl->firstProcess);
    if (impl->fadeRemaining > 0) impl->banks[1 - impl->active].parameters(impl->bpm, impl->firstProcess);
    impl->firstProcess = false;
    for (int i = 0; i < numSamples; ++i) {
        // Match the prototype's fixed input trim. The final soft peak guard is
        // causal and has no lookahead; it cannot certify an interface round trip.
        const Stereo input { bound(channels[0][i], -32, 32) * .72, bound(numChannels > 1 && channels[1] ? channels[1][i] : channels[0][i], -32, 32) * .72 };
        Stereo dry = input;
        if (impl->latency > 0) {
            dry = { impl->dryDelay[0].get(impl->dryWrite), impl->dryDelay[1].get(impl->dryWrite) };
            impl->dryDelay[0].set(impl->dryWrite, input.l); impl->dryDelay[1].set(impl->dryWrite, input.r);
            impl->dryWrite = (impl->dryWrite + 1) % static_cast<std::size_t>(impl->latency);
        }
        Stereo wet = impl->banks[impl->active].process(input);
        if (impl->fadeRemaining > 0) {
            const auto previous = impl->banks[1 - impl->active].process(input);
            if (impl->warmRemaining > 0) { --impl->warmRemaining; wet = previous; }
            else {
                const double mix = 1.0 - static_cast<double>(impl->fadeRemaining) / impl->fadeLength;
                wet = previous * (1 - mix) + wet * mix;
                if (--impl->fadeRemaining == 0 && impl->hasPendingSnapshot) {
                    impl->hasPendingSnapshot = false; impl->beginSnapshot(impl->pendingSnapshot);
                }
            }
        }
        const auto& values = impl->banks[impl->active].snapshot.values;
        impl->bypass = follow(impl->bypass, values[EffectsBypass], impl->bypassCoefficient);
        impl->output = follow(impl->output, values[OutputGain], impl->outputCoefficient);
        const Stereo mixed = wet * (1 - impl->bypass) + dry * impl->bypass;
        channels[0][i] = static_cast<float>(std::tanh(finite(mixed.l)) * impl->output);
        if (numChannels > 1 && channels[1]) channels[1][i] = static_cast<float>(std::tanh(finite(mixed.r)) * impl->output);
        for (int ch = 2; ch < numChannels; ++ch) if (channels[ch]) channels[ch][i] = 0;
    }
}
int Engine::latencySamples() const noexcept { return impl->latency; }
float Engine::trackingFrequency(int side) const noexcept { return impl->banks[impl->active].chains[static_cast<std::size_t>(std::clamp(side, 0, 1))].frequency(); }
float Engine::trackingConfidence(int side) const noexcept { return impl->banks[impl->active].chains[static_cast<std::size_t>(std::clamp(side, 0, 1))].confidence(); }
void Engine::setPitchMonitorEnabled(int side, bool enabled) noexcept {
    if (side < 0 || side > 1) return;
    impl->pitchMonitorEnabled[side] = enabled;
    for (auto& bank : impl->banks) bank.chains[side].setPitchMonitorEnabled(enabled);
}
PitchReading Engine::pitchReading(int side) const noexcept {
    if (!impl->prepared || side < 0 || side > 1) return {};
    return impl->banks[impl->active].chains[side].pitchReading();
}

struct VocalEngine::Impl {
    VocalSpectrum spectrum;
    int mode=0;
    double clarity=.5;
    PitchPedal pitch;
    GuitarSynth synth;
    Values values = defaultValues();
    std::array<History, 2> dry;
    std::size_t write = 0;
    double rate = 48000, blend = 0, blendTarget = 0, gain = 1, gainTarget = 1, smoothing = 0;
    double bypassMix = 0, bypassStep = 0;
    double hardness = 0, holdSeconds = 0;
    bool prepared = false;
    void parameters(bool initial) noexcept {
        pitch.setVocalHardness(hardness);
        pitch.parameters(values, 0, initial);
        synth.setVocalHold(holdSeconds);
        synth.parameters(values, 0, false, initial);
    }
};

VocalEngine::VocalEngine() : impl(new Impl) {}
VocalEngine::~VocalEngine() = default;
void VocalEngine::prepare(double sampleRate) {
    impl->rate = std::isfinite(sampleRate) ? std::clamp(sampleRate, 8000.0, 192000.0) : 48000;
    impl->pitch.prepare(impl->rate);
    impl->pitch.setMonitorEnabled(true);
    impl->synth.prepare(impl->rate, true);
    impl->spectrum.prepare(impl->pitch.latency(),impl->rate);
    for (auto& line : impl->dry) line.prepare(static_cast<std::size_t>(impl->pitch.latency()));
    impl->smoothing = coefficient(.012, impl->rate);
    impl->bypassStep = 1.0 / std::max(1.0, impl->rate * .012);
    impl->prepared = true;
    reset();
}
void VocalEngine::reset() noexcept {
    if (!impl->prepared) return;
    impl->parameters(true);
    impl->pitch.reset(); impl->synth.reset(); impl->spectrum.reset();
    for (auto& line : impl->dry) line.reset();
    impl->write = 0; impl->bypassMix = 0;
    impl->blend = impl->blendTarget; impl->gain = impl->gainTarget;
}
void VocalEngine::setParameters(const Values& values, float synthMix, float outputDb, float hardness, float holdSeconds) noexcept {
    for (std::size_t i = 0; i < parameterCount; ++i) impl->values[i] = sanitizeValue(i, values[i]);
    // The vocal signal path has one pitch stage, followed by a parallel synth.
    // Keep its detector warm at zero blend so automation can fade it in.
    impl->values[sideIndex(0, PitchEnabled)] = 0;
    impl->values[sideIndex(0, PitchMix)] = 1;
    impl->values[sideIndex(0, SynthEnabled)] = 1;
    impl->values[sideIndex(0, SynthMix)] = 1;
    impl->blendTarget = bound(synthMix, 0, 1);
    impl->gainTarget = dbGain(bound(outputDb, -24, 6));
    impl->hardness = bound(hardness, 0, 1);
    impl->holdSeconds = bound(holdSeconds, 0, 1);
}
void VocalEngine::setStudio(int mode, double clarity, int anchor, double window) noexcept {
    impl->mode=mode; impl->clarity=bound(clarity,0,1);
    impl->pitch.setAnchor(anchor,window);
}
void VocalEngine::process(float* const* channels, int numChannels, int numSamples, bool bypass,
                          const double* carrier, const double* gate) noexcept {
    const double octave=std::exp2(impl->values[sideIndex(0,SynthOctave)]);
    if (!impl->prepared || !channels || numChannels < 1 || !channels[0] || numSamples < 1) return;
    impl->parameters(false);
    for (int sample = 0; sample < numSamples; ++sample) {
        const Stereo input { bound(channels[0][sample], -32, 32),
            bound(numChannels > 1 && channels[1] ? channels[1][sample] : channels[0][sample], -32, 32) };
        Stereo dry { impl->dry[0].get(impl->write), impl->dry[1].get(impl->write) };
        impl->dry[0].set(impl->write, input.l); impl->dry[1].set(impl->write, input.r);
        auto tuned = impl->pitch.process(input);
        auto generated = impl->synth.process(tuned, tuned);
        impl->spectrum.process(impl->pitch,tuned,generated,dry,impl->mode,impl->clarity,
                               impl->synth.voiceHz()*octave, carrier?carrier[sample]:0, gate?gate[sample]:0);
        impl->write = (impl->write + 1) % static_cast<std::size_t>(impl->pitch.latency());
        impl->blend = follow(impl->blend, impl->blendTarget, impl->smoothing);
        impl->gain = follow(impl->gain, impl->gainTarget, impl->smoothing);
        impl->bypassMix = bypass ? std::min(1.0, impl->bypassMix + impl->bypassStep) : std::max(0.0, impl->bypassMix - impl->bypassStep);
        const auto wet = (tuned * (1 - impl->blend) + generated * impl->blend) * impl->gain;
        const auto result = wet * (1 - impl->bypassMix) + dry * impl->bypassMix;
        channels[0][sample] = static_cast<float>(finite(result.l));
        if (numChannels > 1 && channels[1]) channels[1][sample] = static_cast<float>(finite(result.r));
        for (int ch = 2; ch < numChannels; ++ch) if (channels[ch]) channels[ch][sample] = 0;
    }
}
int VocalEngine::latencySamples() const noexcept { return impl->prepared ? impl->pitch.latency()*2 : 0; }
PitchReading VocalEngine::pitchReading() const noexcept { return impl->prepared ? impl->pitch.reading() : PitchReading {}; }

} // namespace amp
