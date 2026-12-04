import test from 'node:test';
import assert from 'node:assert/strict';
import { performance } from 'node:perf_hooks';
import { GuitarSynth } from '../dist/amps/playground/synth-dsp.js';

const DEFAULTS = {
  enabled: 1, mix: 1, wave: 0, octave: 0, wave2: 3, octave2: 0,
  detune: 0, oscMix: 0.35, cutoff: 2600, resonance: 0.8,
  attack: 0.01, release: 0.16, glide: 0.035,
  trackingReference: 0, trackingSemitones: 0,
};

function parameters(settings = {}) {
  return Object.fromEntries(Object.entries({ ...DEFAULTS, ...settings }).map(([key, value]) => [key, new Float32Array(Array.isArray(value) ? value : [value])]));
}

function tone(frequency, seconds = 0.45, rate = 48000, amplitude = 0.2, harmonics = [1]) {
  return Float32Array.from({ length: Math.round(seconds * rate) }, (_, frame) => {
    const phase = 2 * Math.PI * frequency * frame / rate;
    let value = 0;
    for (let harmonic = 0; harmonic < harmonics.length; harmonic++) value += Math.sin(phase * (harmonic + 1)) * harmonics[harmonic];
    return amplitude * value;
  });
}

function render(channels, settings = {}, rate = 48000, mutate = null, referenceChannels = null) {
  const synth = new GuitarSynth(rate);
  const values = parameters(settings);
  const output = channels.map(channel => new Float32Array(channel.length));
  const history = [];
  let firstVoice = null;
  for (let start = 0; start < channels[0].length; start += 128) {
    const end = Math.min(start + 128, channels[0].length);
    if (mutate) mutate(values, start, synth);
    synth.process(channels.map(channel => channel.subarray(start, end)), output.map(channel => channel.subarray(start, end)), values, referenceChannels?.map(channel => channel.subarray(start, end)));
    if (firstVoice === null && synth.frequency > 0) firstVoice = end / rate;
    history.push(synth.frequency);
  }
  return { output, synth, history, firstVoice };
}

const rms = (values, start = 0, end = values.length) => {
  let sum = 0;
  for (let i = start; i < end; i++) sum += values[i] ** 2;
  return Math.sqrt(sum / Math.max(1, end - start));
};

function measuredFrequency(values, rate, start = Math.round(rate * 0.25), end = values.length) {
  const crossings = [];
  for (let index = Math.max(1, start); index < end; index++) {
    if (values[index - 1] <= 0 && values[index] > 0) {
      crossings.push(index - 1 - values[index - 1] / (values[index] - values[index - 1]));
    }
  }
  assert.ok(crossings.length > 3, 'a sounding note must have enough measured cycles');
  return (crossings.length - 1) * rate / (crossings.at(-1) - crossings[0]);
}

test('disabled and zero-wet paths preserve finite stereo input sample for sample', () => {
  const left = tone(110), right = tone(330, 0.45, 48000, 0.09);
  for (const settings of [{ enabled: 0 }, { mix: 0 }]) {
    const { output } = render([left, right], settings);
    assert.deepEqual(output[0], left);
    assert.deepEqual(output[1], right);
  }
  const disabled = render([left], { enabled: 0 }).synth;
  assert.equal(disabled.analysisCount, 0, 'legacy bypass does not spend CPU on pitch analysis');
});

test('standard guitar notes track at 44.1 and 48 kHz without octave errors', () => {
  for (const rate of [44100, 48000]) {
    for (const frequency of [65.406, 82.407, 110, 146.832, 196, 246.942, 329.628, 659.255, 1318.51]) {
      const { synth, output, firstVoice } = render([tone(frequency, 0.35, rate)], { wave: 3, oscMix: 0, glide: 0 }, rate);
      assert.ok(Math.abs(1200 * Math.log2(synth.frequency / frequency)) < 5, `${frequency} Hz @ ${rate}: got ${synth.frequency}`);
      assert.ok(synth.confidence > 0.95, `${frequency} Hz should have a confident estimate`);
      assert.ok(firstVoice > 0.02 && firstVoice < 0.065, `initial capture took ${firstVoice} seconds`);
      assert.ok(rms(output[0], Math.round(rate * 0.15)) > 0.02, 'valid input makes audible synthesized output');
    }
  }
});

test('a louder second harmonic still yields the fundamental on single guitar notes', () => {
  for (const frequency of [82.407, 110, 196, 329.628, 659.255]) {
    const { synth } = render([tone(frequency, 0.5, 48000, 0.2, [0.28, 1, 0.35, 0.1])]);
    assert.ok(Math.abs(1200 * Math.log2(synth.frequency / frequency)) < 18, `${frequency} Hz harmonic-rich note: got ${synth.frequency}`);
  }
});

test('a clean low-E reference produces the known octave-down synth note below the detector range', () => {
  for (const rate of [44100, 48000]) {
    const reference = tone(82.407, 0.8, rate);
    const shifted = tone(82.407 / 2, 0.8, rate);
    const { output, synth } = render([shifted], {
      wave: 3, oscMix: 0, glide: 0, trackingReference: 1, trackingSemitones: -12,
    }, rate, null, [reference]);
    assert.ok(Math.abs(1200 * Math.log2(synth.frequency / 82.407)) < 5, 'the detector follows the clean reference');
    assert.ok(Math.abs(measuredFrequency(output[0], rate) - 82.407 / 2) < 0.15, 'the audible synth restores the exact known octave shift');
    assert.ok(rms(output[0], Math.round(rate * 0.2)) > 0.03, 'an octave-down low E remains audible');
  }
});

test('continuous clean reference cannot sound through silent or gated main audio', () => {
  const reference = tone(82.407, 1, 48000, 0.8);
  const silent = new Float32Array(48000);
  const settings = { wave: 3, oscMix: 0, trackingReference: 1, trackingSemitones: -12, release: 0.04 };
  const fresh = render([silent], settings, 48000, null, [reference]);
  assert.ok(fresh.synth.frequency > 0, 'the reference itself is a valid trackable note');
  assert.ok(fresh.output[0].every(value => value === 0), 'reference amplitude never enters the output or envelope');
  assert.equal(fresh.synth.envelope, 0);
  const gated = new Float32Array(48000);
  gated.set(tone(41.2035, 0.2));
  const released = render([gated], settings, 48000, null, [reference]);
  assert.ok(rms(released.output[0], 5000, 8500) > 0.02);
  assert.ok(rms(released.output[0], 35000) < 1e-6, 'the synth releases after the main signal closes even if the reference continues');
});

test('reference transposition includes cents and combines with oscillator detune without changing dry audio', () => {
  const sourceFrequency = 110;
  const reference = tone(sourceFrequency, 0.8);
  for (const trackingSemitones of [-24, -11.63, 12.5]) {
    const frequency = sourceFrequency * 2 ** (trackingSemitones / 12);
    const input = tone(frequency, 0.8);
    const settings = { wave: 3, wave2: 3, oscMix: 1, detune: 25, glide: 0, trackingReference: 1, trackingSemitones };
    const { output } = render([input], settings, 48000, null, [reference]);
    const actual = measuredFrequency(output[0], 48000);
    const expected = frequency * 2 ** (25 / 1200);
    assert.ok(Math.abs(1200 * Math.log2(actual / expected)) < 5, `${trackingSemitones} semitones plus25 cents produced ${actual} instead of ${expected}`);
    for (const bypass of [{ enabled: 0 }, { mix: 0 }]) {
      const dry = render([input], { ...settings, ...bypass }, 48000, null, [reference]).output[0];
      assert.deepEqual(dry, input, 'reference processing cannot change disabled or zero-wet output');
    }
  }
});

test('a missing reference falls back to main tracking without transposing the already shifted signal again', () => {
  const input = tone(110, 0.6);
  const { output, synth } = render([input], { wave: 3, oscMix: 0, trackingReference: 1, trackingSemitones: -12 });
  assert.equal(synth.trackingReference, false);
  assert.ok(Math.abs(measuredFrequency(output[0], 48000) - 110) < 0.4);
});

test('changing tracking input clears detector history while preserving oscillator phase and pitch', () => {
  const synth = new GuitarSynth(48000);
  const values = parameters({ wave: 3, oscMix: 0, glide: 0 });
  const main = tone(110, 1), reference = tone(220, 1);
  const output = new Float32Array(128);
  for (let start = 0; start < 12032; start += 128) synth.process([main.subarray(start, start + 128)], [output], values, [reference.subarray(start, start + 128)]);
  assert.ok(synth.frequency > 0 && synth.hasPitchHistory);
  const phase = synth.phase;
  const audible = synth.oscillatorFrequency * synth.trackingRatio;
  values.trackingReference[0] = 1;
  values.trackingSemitones[0] = -12;
  synth.process([main.subarray(12032, 12033)], [output.subarray(0, 1)], values, [reference.subarray(12032, 12033)]);
  assert.equal(synth.frequency, 0);
  assert.equal(synth.confidence, 0);
  assert.equal(synth.candidateCount, 0);
  assert.equal(synth.hasPitchHistory, false);
  assert.ok(synth.collected < synth.analysisLength);
  assert.ok(Math.abs(synth.oscillatorFrequency * synth.trackingRatio - audible) < 1e-9);
  assert.ok(Math.abs(synth.phase - (phase + audible / 48000) % 1) < 1e-9, 'changing detector source cannot reset or jump oscillator phase');
  for (let start = 12160; start + 128 <= main.length; start += 128) synth.process([main.subarray(start, start + 128)], [output], values, [reference.subarray(start, start + 128)]);
  assert.ok(Math.abs(synth.frequency - 220) < 0.5);
  assert.ok(Math.abs(synth.oscillatorFrequency * synth.trackingRatio - 110) < 0.5);
  const nextPhase = synth.phase;
  values.trackingReference[0] = 0;
  synth.process([main.subarray(0, 1)], [output.subarray(0, 1)], values, [reference.subarray(0, 1)]);
  assert.ok(Math.abs(synth.phase - (nextPhase + synth.oscillatorFrequency / 48000) % 1) < 1e-9);
});

test('known reference transposition changes smooth over time without re-running pitch acquisition', () => {
  const synth = new GuitarSynth(48000);
  const values = parameters({ wave: 3, oscMix: 0, glide: 0, trackingReference: 1 });
  const input = tone(220, 0.7), output = new Float32Array(128);
  for (let start = 0; start < 12032; start += 128) synth.process([input.subarray(start, start + 128)], [output], values, [input.subarray(start, start + 128)]);
  values.trackingSemitones[0] = -12;
  synth.process([input.subarray(12032, 12160)], [output], values, [input.subarray(12032, 12160)]);
  const changingFrequency = synth.oscillatorFrequency * synth.trackingRatio;
  assert.ok(changingFrequency > 150 && changingFrequency < 219, 'the offset must not jump directly to the new octave');
  assert.ok(synth.hasPitchHistory && synth.frequency > 0, 'changing a known offset does not invalidate a clean reference');
  for (let start = 12160; start + 128 <= input.length; start += 128) synth.process([input.subarray(start, start + 128)], [output], values, [input.subarray(start, start + 128)]);
  assert.ok(Math.abs(synth.oscillatorFrequency * synth.trackingRatio - 110) < 0.5);
});

test('silence and unpitched noise cannot start a synth note, and releases do not stick', () => {
  const silent = new Float32Array(48000);
  assert.ok(render([silent]).output[0].every(value => value === 0));
  let seed = 47;
  const noise = Float32Array.from({ length: 48000 }, () => {
    seed = (Math.imul(seed, 1664525) + 1013904223) | 0;
    return (seed / 2147483648) * 0.06;
  });
  const noisy = render([noise]);
  assert.ok(noisy.output[0].every(value => value === 0), 'random noise should not be voiced');
  const signal = new Float32Array(48000);
  signal.set(tone(220, 0.2));
  const { output, synth } = render([signal], { release: 0.04 });
  assert.ok(rms(output[0], 4800, 9000) > 0.02);
  assert.ok(rms(output[0], 12000, 14000) > 0.0005, 'a release tail is audible after the input stops');
  assert.ok(rms(output[0], 35000) < 1e-6, 'the release reaches silence');
  assert.equal(synth.frequency, 0);
});

test('attack and release controls change the envelope without changing tracked pitch', () => {
  const signal = new Float32Array(48000);
  signal.set(tone(220, 0.25));
  const fast = render([signal], { wave: 3, oscMix: 0, attack: 0.002, release: 0.025 }).output[0];
  const slow = render([signal], { wave: 3, oscMix: 0, attack: 0.2, release: 0.3 }).output[0];
  assert.ok(rms(fast, 3000, 4800) > rms(slow, 3000, 4800) * 2, 'long attack softens the start');
  assert.ok(rms(slow, 30000, 35000) > rms(fast, 30000, 35000) * 50, 'long release holds a fading tail');
});

test('two oscillators have independent waves, octave, detune, and a bounded blend', () => {
  const input = tone(220, 0.8);
  const first = render([input], { wave: 3, octave: -1, wave2: 3, octave2: 1, oscMix: 0, glide: 0 }).output[0];
  const second = render([input], { wave: 3, octave: -1, wave2: 3, octave2: 1, oscMix: 1, glide: 0 }).output[0];
  assert.ok(Math.abs(measuredFrequency(first, 48000) - 110) < 0.6);
  assert.ok(Math.abs(measuredFrequency(second, 48000) - 440) < 1.6);
  const detuned = render([input], { wave: 3, wave2: 3, octave2: 1, detune: 25, oscMix: 1, glide: 0 }).output[0];
  assert.ok(Math.abs(measuredFrequency(detuned, 48000) - 440 * 2 ** (25 / 1200)) < 1.6);
  const firstOnlyA = render([input], { oscMix: 0, wave2: 0 }).output[0];
  const firstOnlyB = render([input], { oscMix: 0, wave2: 3, octave2: 1, detune: 25 }).output[0];
  assert.deepEqual(firstOnlyA, firstOnlyB, 'silent oscillator 2 controls cannot change oscillator 1');
  const secondOnlyA = render([input], { oscMix: 1, wave: 0 }).output[0];
  const secondOnlyB = render([input], { oscMix: 1, wave: 2, octave: -1 }).output[0];
  assert.deepEqual(secondOnlyA, secondOnlyB, 'silent oscillator 1 controls cannot change oscillator 2');
  const blends = [0, 0.5, 1].map(oscMix => render([input], { wave: 0, wave2: 1, oscMix }).output[0]);
  assert.notDeepEqual(blends[0], blends[1]);
  assert.notDeepEqual(blends[1], blends[2]);
  for (const values of blends) assert.ok(values.every(value => Number.isFinite(value) && Math.abs(value) <= 1));
});

test('all four waves sound distinct and the shared low-pass filter removes brightness', () => {
  const input = tone(220, 0.5);
  const waves = [0, 1, 2, 3].map(wave => render([input], { wave, oscMix: 0 }).output[0]);
  for (let a = 0; a < waves.length; a++) {
    assert.ok(rms(waves[a], 10000) > 0.01);
    for (let b = a + 1; b < waves.length; b++) assert.notDeepEqual(waves[a], waves[b]);
  }
  const dull = render([input], { wave: 0, oscMix: 0, cutoff: 120, resonance: 0.5 }).output[0];
  const bright = render([input], { wave: 0, oscMix: 0, cutoff: 8000, resonance: 0.5 }).output[0];
  assert.ok(rms(bright, 15000) > rms(dull, 15000) * 3, 'a cutoff below the note attenuates the synth');
});

test('pitch follows bends continuously and establishes a new distant note', () => {
  const rate = 48000;
  let phase = 0;
  const input = Float32Array.from({ length: rate }, (_, frame) => {
    const frequency = frame < rate * 0.6 ? 220 * 2 ** (Math.max(0, frame / rate - 0.2) / 0.4 / 6) : 440;
    phase += 2 * Math.PI * frequency / rate;
    return Math.sin(phase) * 0.2;
  });
  const { synth, history } = render([input], { glide: 0.02 });
  const middle = history[Math.floor(0.48 * rate / 128)];
  assert.ok(middle > 230 && middle < 250, `bend frequency ${middle}`);
  assert.ok(Math.abs(synth.frequency - 440) < 2, `new note got ${synth.frequency}`);
});

test('out-of-phase stereo still tracks, while dry stereo separation survives blending', () => {
  const left = tone(196, 0.4);
  const right = Float32Array.from(left, value => -value);
  const wet = render([left, right]);
  assert.ok(Math.abs(wet.synth.frequency - 196) < 1);
  assert.deepEqual(wet.output[0], wet.output[1], 'the resynthesized voice is centered');
  const mixed = render([left, right], { mix: 0.4 });
  for (let i = 15000; i < left.length; i++) {
    assert.ok(Math.abs((mixed.output[0][i] - mixed.output[1][i]) - (left[i] - right[i]) * 0.6) < 4e-8);
  }
});

test('non-finite input, hostile parameters, and rapid modulation stay finite and bounded', () => {
  const input = tone(330, 0.7, 48000, 0.9);
  input[333] = NaN; input[444] = Infinity; input[555] = -Infinity;
  const { output, synth } = render([input], { attack: NaN, release: Infinity, detune: Infinity }, 48000, (values, frame) => {
    values.wave[0] = (frame / 128) % 4;
    values.wave2[0] = (frame / 128 + 2) % 4;
    values.cutoff[0] = frame % 256 ? 120 : 8000;
    values.resonance[0] = frame % 256 ? 0.5 : 6;
    values.octave[0] = frame % 256 ? -1 : 1;
    values.oscMix[0] = frame % 256 ? 0 : 1;
  });
  assert.ok(output[0].every(value => Number.isFinite(value) && Math.abs(value) <= 1));
  assert.ok(Number.isFinite(synth.filter1) && Number.isFinite(synth.filter2));
  const disabled = render([input], { enabled: 0 }).output[0];
  assert.ok(disabled.every(Number.isFinite));
  assert.equal(disabled[333], 0);
});

test('a-rate bypass and dry/wet values take effect per sample', () => {
  const synth = new GuitarSynth(48000);
  const input = new Float32Array(128).fill(0.2);
  const output = new Float32Array(128);
  const values = parameters({ enabled: Array.from({ length: 128 }, (_, i) => i < 64 ? 0 : 1), mix: 1 });
  synth.process([input], [output], values);
  assert.ok(output.subarray(0, 64).every(value => value === input[0]));
  assert.ok(output.subarray(64).every(value => value === 0), 'wet path waits for a confident pitch');
});

test('disabling clears the sounding voice before re-enabling on silence', () => {
  const synth = new GuitarSynth(48000);
  const values = parameters();
  const input = tone(220, 0.15);
  const output = new Float32Array(128);
  for (let start = 0; start + 128 <= input.length; start += 128) synth.process([input.subarray(start, start + 128)], [output], values);
  assert.ok(synth.frequency > 0 && synth.envelope > 0);
  const silence = new Float32Array(128);
  values.enabled[0] = 0;
  synth.process([silence], [output], values);
  assert.equal(synth.frequency, 0);
  assert.equal(synth.envelope, 0);
  values.enabled[0] = 1;
  synth.process([silence], [output], values);
  assert.ok(output.every(value => value === 0), 'a previous note cannot resume after bypass');
});

test('DSP uses a bounded analysis schedule and runs comfortably faster than real time', context => {
  // This records an indicative Node CPU measurement, not a mobile-device or
  // browser audio-latency guarantee. A broad ceiling catches runaway work.
  const input = tone(110, 1);
  render([input]); // Warm the JavaScript engine before timing.
  const start = performance.now();
  const renders = Array.from({ length: 4 }, () => render([input], { wave: 2, wave2: 2 }));
  const milliseconds = performance.now() - start;
  for (const { synth } of renders) assert.ok(synth.analysisCount <= 100, 'analysis runs at most once per 128 decimated samples');
  context.diagnostic(`Four voices, one second each: ${milliseconds.toFixed(1)} ms Node CPU wall time (${(milliseconds / 10).toFixed(1)}% of a one-second real-time budget).`);
  assert.ok(milliseconds < 3000, 'bounded detector should not take seconds of CPU per second per voice');
});
