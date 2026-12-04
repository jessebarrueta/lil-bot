import test from 'node:test';
import assert from 'node:assert/strict';
import { PitchShifter } from '../dist/amps/playground/pitch-dsp.js';

const RATE = 48000;
const TAU = Math.PI * 2;
const params = values => Object.fromEntries(Object.entries({ enabled: 1, semitones: -12, cents: 0, mix: 1, ...values }).map(([key, value]) => [key, Float32Array.of(value)]));
const sine = (frequency, seconds, rate = RATE, amplitude = 0.4) => Float32Array.from({ length: Math.round(seconds * rate) }, (_, index) => amplitude * Math.sin(index * 2 * Math.PI * frequency / rate));

function render(channels, settings = {}, rate = RATE, shifter = new PitchShifter(rate), blockSize = 128) {
  const output = channels.map(channel => new Float32Array(channel.length));
  const parameters = params(settings);
  for (let offset = 0; offset < output[0].length; offset += blockSize) {
    const end = Math.min(offset + blockSize, output[0].length);
    shifter.process(channels.map(channel => channel.subarray(offset, end)), output.map(channel => channel.subarray(offset, end)), parameters);
  }
  return { output, shifter };
}

function energy(signal, start = 0, end = signal.length) {
  let sum = 0;
  for (let i = start; i < end; i++) sum += signal[i] ** 2;
  return sum / Math.max(1, end - start);
}

// A windowed Goertzel scan checks the actual rendered waveform, independently
// of the shifter's internal ratio. Decimation keeps these fixtures inexpensive.
function spectralMeasurement(signal, expected, rate = RATE) {
  const stride = Math.max(1, Math.floor(rate / 6000));
  const start = Math.floor(rate * 0.3);
  const count = Math.floor(Math.min(rate * 1.6, signal.length - start) / stride);
  const samples = Float64Array.from({ length: count }, (_, i) => signal[start + i * stride] * (0.5 - 0.5 * Math.cos(2 * Math.PI * i / (count - 1))));
  const sampleRate = rate / stride;
  const powerAt = frequency => {
    const coefficient = 2 * Math.cos(2 * Math.PI * frequency / sampleRate);
    let first = 0, second = 0;
    for (const value of samples) {
      const next = value + coefficient * first - second;
      second = first; first = next;
    }
    return first * first + second * second - coefficient * first * second;
  };
  let bestFrequency = 0, bestPower = -1;
  const radius = Math.max(12, expected * 0.025);
  for (let frequency = Math.max(1, expected - radius); frequency <= expected + radius; frequency += 0.2) {
    const power = powerAt(frequency);
    if (power > bestPower) { bestPower = power; bestFrequency = frequency; }
  }
  const coarse = bestFrequency;
  for (let frequency = coarse - 0.22; frequency <= coarse + 0.22; frequency += 0.02) {
    const power = powerAt(frequency);
    if (power > bestPower) { bestPower = power; bestFrequency = frequency; }
  }
  const before = powerAt(bestFrequency - 0.02), after = powerAt(bestFrequency + 0.02);
  const denominator = before - 2 * bestPower + after;
  if (denominator < 0) bestFrequency += Math.max(-1, Math.min(1, 0.5 * (before - after) / denominator)) * 0.02;
  return { frequency: bestFrequency, amplitude: Math.sqrt(Math.max(0, bestPower)) * 4 / count };
}
const spectralPeak = (signal, expected, rate = RATE) => spectralMeasurement(signal, expected, rate).frequency;

test('pitch pedal transposes the original signal by octaves and semitones at 44.1/48/96 kHz', () => {
  for (const rate of [44100, 48000, 96000]) {
    for (const semitones of [-24, -12, 7, 12]) {
      const source = sine(440, 2, rate);
      const shifted = render([source], { semitones }, rate).output[0];
      const expected = 440 * 2 ** (semitones / 12);
      const found = spectralPeak(shifted, expected, rate);
      assert.ok(Math.abs(found - expected) < 0.5, `${rate} Hz, ${semitones} semitones: expected ${expected}, measured ${found}`);
      assert.ok(energy(shifted, rate / 4) > 0.005, 'transposition must produce audible source audio');
    }
  }
});

test('fine cents detune changes rendered pitch independently of semitone control', () => {
  for (const cents of [-75, 25, 50, 100]) {
    const source = sine(440, 2.5);
    const shifted = render([source], { semitones: 0, cents }).output[0];
    const expected = 440 * 2 ** (cents / 1200);
    assert.ok(Math.abs(spectralPeak(shifted, expected) - expected) < 0.5);
  }
});

test('dry, disabled, and initially neutral states are sample-exact for ordinary audio', () => {
  const source = Float32Array.from({ length: 4096 }, (_, index) => Math.sin(index * 0.31) * 1.6);
  for (const settings of [{ enabled: 0 }, { mix: 0 }, { semitones: 0, cents: 0 }, { semitones: 1, cents: -100 }]) {
    assert.deepEqual(render([source], settings).output[0], source);
  }
});

test('stereo phase/timing is linked and a mono source duplicates coherently', () => {
  const left = sine(330, 0.6), right = Float32Array.from(left, value => value * -0.25);
  const stereo = render([left, right], { semitones: 5 }).output;
  for (let i = 0; i < left.length; i++) assert.ok(Math.abs(stereo[1][i] + stereo[0][i] * 0.25) < 2e-7);
  const shifter = new PitchShifter(RATE), output = [new Float32Array(left.length), new Float32Array(left.length)];
  shifter.process([left], output, params({ semitones: 5 }));
  assert.deepEqual(output[0], output[1]);
});

test('independent stereo notes stay independent without cross-channel leakage', () => {
  const notes = [197.31, 293.7], ratio = 2 ** ((-7 + 0.37) / 12);
  const output = render(notes.map(note => sine(note, 2.5)), { semitones: -7, cents: 37 }).output;
  for (let channel = 0; channel < 2; channel++) {
    const own = spectralMeasurement(output[channel], notes[channel] * ratio);
    const other = spectralMeasurement(output[channel], notes[1 - channel] * ratio);
    assert.ok(Math.abs(1200 * Math.log2(own.frequency / (notes[channel] * ratio))) < 5);
    assert.ok(own.amplitude > 0.04 && other.amplitude < own.amplitude * 0.01, 'the other stereo channel must remain at least 40 dB below the intended tone');
  }
});

test('multiple simultaneous tones survive transposition without a pitch detector', () => {
  const source = Float32Array.from(sine(220, 2), (value, i) => value * 0.5 + 0.15 * Math.sin(i * 2 * Math.PI * 330 / RATE));
  const shifted = render([source], { semitones: -12 }).output[0];
  assert.ok(Math.abs(spectralPeak(shifted, 110) - 110) < 0.5);
  assert.ok(Math.abs(spectralPeak(shifted, 165) - 165) < 0.5, 'the second chord tone must be 165 Hz, not a grain-period sideband such as 160 Hz');
});

test('nonaligned guitar pitches and cents remain in tune instead of snapping to grain sidebands', () => {
  for (const [input, semitones, cents] of [[82.4069, -12, 0], [82.4069, -12, 25], [329.6276, -7, 25], [261.6256, 7, -33], [146.8324, -24, 0], [197.31, 7, 37], [443.17, -7, -61], [987.767, 12, 37]]) {
    const source = sine(input, 2.5), shifted = render([source], { semitones, cents }).output[0];
    const expected = input * 2 ** ((semitones + cents / 100) / 12);
    const measured = spectralMeasurement(shifted, expected);
    const errorCents = Math.abs(1200 * Math.log2(measured.frequency / expected));
    assert.ok(errorCents < 5, `${input} Hz at ${semitones} semitones/${cents} cents: expected ${expected}, measured ${measured.frequency}, error ${errorCents} cents`);
    assert.ok(measured.amplitude > 0.04, `Expected a real shifted tone, not a weak sidelobe: ${JSON.stringify(measured)}`);
  }
});

test('inharmonic three-note chords retain all independently tuned partials', () => {
  const notes = [196, 277.183, 369.994], semitones = -7, cents = 37;
  const input = Float32Array.from({ length: RATE * 2.5 }, (_, i) => notes.reduce((value, note) => value + 0.12 * Math.sin(TAU * note * i / RATE), 0));
  const output = render([input], { semitones, cents }).output[0];
  const measurements = notes.map(note => {
    const expected = note * 2 ** ((semitones + cents / 100) / 12), measured = spectralMeasurement(output, expected);
    return { expected, ...measured, errorCents: Math.abs(1200 * Math.log2(measured.frequency / expected)) };
  });
  const strongest = Math.max(...measurements.map(measurement => measurement.amplitude));
  for (const measurement of measurements) {
    assert.ok(measurement.errorCents < 10, `Chord partial is mistuned: ${JSON.stringify(measurements)}`);
    assert.ok(measurement.amplitude > 0.01 && measurement.amplitude > strongest / 4, `Chord partial disappeared: ${JSON.stringify(measurements)}`);
  }
});

test('phase-vocoder output protection and convex dry/wet mixing preserve headroom', () => {
  const source = Float32Array.from({ length: RATE / 2 }, (_, i) => 0.31 * Math.sin(i * 1.73) + 0.27 * Math.sin(i * 0.119));
  const peak = source.reduce((maximum, value) => Math.max(maximum, Math.abs(value)), 0);
  for (const mix of [0.15, 0.5, 1]) {
    const shifted = render([source], { semitones: 12, cents: 100, mix }).output[0];
    assert.ok(shifted.every(value => Number.isFinite(value) && Math.abs(value) <= peak + 1e-7));
  }
});

test('pitch changes are smooth and a return to neutral settles to exact dry', () => {
  const shifter = new PitchShifter(RATE);
  const source = sine(220, 0.4);
  render([source], { semitones: -12 }, RATE, shifter);
  const changed = render([source], { semitones: 12, cents: 25 }, RATE, shifter).output[0];
  let jump = 0;
  for (let i = 1; i < changed.length; i++) jump = Math.max(jump, Math.abs(changed[i] - changed[i - 1]));
  assert.ok(jump < 0.06, `unexpected discontinuity: ${jump}`);
  const neutral = render([source], { semitones: 0, cents: 0 }, RATE, shifter).output[0];
  assert.deepEqual(neutral.subarray(RATE / 4), source.subarray(RATE / 4));
});

test('a-rate enable and mix values include exact dry samples and keep buffers warm', () => {
  const shifter = new PitchShifter(RATE);
  const source = sine(440, 0.3);
  render([source], { enabled: 0 }, RATE, shifter);
  const input = source.subarray(0, 128), output = [new Float32Array(128)];
  const parameters = params({});
  parameters.enabled = Float32Array.from({ length: 128 }, (_, i) => i < 64 ? 0 : 1);
  parameters.mix = Float32Array.from({ length: 128 }, (_, i) => i < 96 ? 1 : 0);
  shifter.process([input], output, parameters);
  assert.deepEqual(output[0].subarray(0, 64), input.subarray(0, 64));
  assert.deepEqual(output[0].subarray(96), input.subarray(96));
  assert.ok(energy(output[0], 64, 96) > 0.001);
});

test('inactive pedals skip FFT work and reactivation fills smoothly without a silent hole', () => {
  const shifter = new PitchShifter(RATE), original = shifter._fft.bind(shifter);
  let transforms = 0;
  shifter._fft = (...args) => { transforms++; return original(...args); };
  const input = sine(197.31, 0.5);
  for (const settings of [{ enabled: 0 }, { mix: 0 }, { semitones: 0, cents: 0 }]) {
    const result = render([input], settings, RATE, new PitchShifter(RATE)).output[0];
    assert.deepEqual(result, input);
  }
  assert.deepEqual(render([input], { enabled: 0 }, RATE, shifter).output[0], input);
  assert.equal(transforms, 0, 'disabled legacy tones should never run an FFT');
  const resumed = render([input], { semitones: -12 }, RATE, shifter).output[0];
  assert.deepEqual(resumed.subarray(0, shifter.size), input.subarray(0, shifter.size), 'dry input stays audible while the spectral buffer starts');
  assert.ok(transforms > 0);
  assert.ok(energy(resumed, 0, shifter.size + shifter.hop) > 0.01, 'activation should not replace the input with unfilled zeros');
  const expected = 197.31 / 2, measured = spectralMeasurement(resumed, expected);
  assert.ok(Math.abs(1200 * Math.log2(measured.frequency / expected)) < 5);
  const before = transforms;
  assert.deepEqual(render([input], { enabled: 0 }, RATE, shifter).output[0], input);
  assert.equal(transforms, before, 'disabling again should stop FFT work immediately');
});

test('silence flushes the finite delay history and malformed inputs stay bounded', () => {
  for (const rate of [44100, 48000, 96000]) {
    const shifter = new PitchShifter(rate);
    const source = sine(440, 0.25, rate);
    source[0] = NaN; source[3] = Infinity; source[5] = -Infinity;
    const shifted = render([source], { semitones: -12, cents: NaN, mix: Infinity }, rate, shifter).output[0];
    assert.ok(shifted.every(value => Number.isFinite(value) && Math.abs(value) <= 0.400001));
    const silent = render([new Float32Array(rate / 3)], {}, rate, shifter).output[0];
    assert.ok(silent.subarray(Math.ceil(rate * 0.11)).every(value => value === 0));
    const emptyOutput = [new Float32Array(128)];
    shifter.process([], emptyOutput, {});
    assert.ok(emptyOutput[0].every(value => value === 0));
  }
  for (const invalidRate of [NaN, Infinity, 0, -1]) {
    const shifter = new PitchShifter(invalidRate), output = [new Float32Array(128)];
    shifter.process([[Number.MAX_VALUE, -Number.MAX_VALUE, NaN]], output, params({ semitones: Infinity }));
    assert.ok(output[0].every(value => Number.isFinite(value) && Math.abs(value) <= 32));
  }
});

test('render block boundaries do not change the audio', () => {
  const source = sine(440, 0.4);
  const expected = render([source], { semitones: -7, cents: 35 }, RATE, undefined, 128).output[0];
  for (const size of [1, 63, 511, 2048]) {
    assert.deepEqual(render([source], { semitones: -7, cents: 35 }, RATE, undefined, size).output[0], expected);
  }
});

test('reports the processing delay and four-instance stereo CPU/memory fixture', t => {
  const instances = Array.from({ length: 4 }, () => new PitchShifter(RATE));
  const settings = [-12, -7, 5, 12].map((semitones, index) => params({ semitones, cents: index * 7 }));
  const source = [sine(329.6276, 1), sine(220, 1)];
  const outputs = instances.map(() => [new Float32Array(128), new Float32Array(128)]);
  const started = performance.now();
  for (let i = 0; i < RATE; i += 128) {
    const end = Math.min(i + 128, RATE), input = source.map(channel => channel.subarray(i, end));
    for (let voice = 0; voice < instances.length; voice++) {
      instances[voice].process(input, outputs[voice].map(channel => channel.subarray(0, end - i)), settings[voice]);
    }
  }
  const milliseconds = performance.now() - started;
  const disabledSettings = params({ enabled: 0 });
  const disabledStarted = performance.now();
  for (let i = 0; i < RATE; i += 128) {
    const end = Math.min(i + 128, RATE), input = source.map(channel => channel.subarray(i, end));
    for (let voice = 0; voice < instances.length; voice++) instances[voice].process(input, outputs[voice].map(channel => channel.subarray(0, end - i)), disabledSettings);
  }
  const disabledMilliseconds = performance.now() - disabledStarted;
  const one = instances[0];
  const byteLength = value => ArrayBuffer.isView(value) ? value.byteLength : 0;
  const bytes = Object.values(one).reduce((sum, value) => sum + byteLength(value), 0)
    + one.channels.reduce((sum, channel) => sum + Object.values(channel).reduce((subtotal, value) => subtotal + byteLength(value), 0), 0);
  assert.equal(one.latencyFrames, 2048);
  assert.ok(outputs.flat().every(channel => channel.every(Number.isFinite)));
  t.diagnostic(JSON.stringify({ instances: 4, stereo: true, audioSeconds: 1, activeMilliseconds: Number(milliseconds.toFixed(1)), disabledMilliseconds: Number(disabledMilliseconds.toFixed(1)), sampleRate: RATE, fftFrames: one.size, hopFrames: one.hop, nominalLatencyFrames: one.latencyFrames, nominalLatencyMilliseconds: one.latencyFrames / RATE * 1000, typedArrayBytesPerInstance: bytes, note: 'Node fixture on this executor; not a browser/mobile real-time guarantee.' }));
});
