import test from 'node:test';
import assert from 'node:assert/strict';
import { PitchShifter } from '../dist/amps/playground/pitch-dsp.js';
import { PitchCorrection } from '../dist/amps/playground/correction-dsp.js';

const RATE = 48000;
const TAU = 2 * Math.PI;
const noteFrequency = note => 440 * 2 ** ((note - 69) / 12);
const centsFrom = (actual, expected) => 1200 * Math.log2(actual / expected);
const sine = (frequency, seconds = 2, rate = RATE, amplitude = 0.3) => Float32Array.from(
  { length: Math.round(seconds * rate) }, (_, frame) => amplitude * Math.sin(TAU * frequency * frame / rate),
);
const notes = (...allowed) => Object.fromEntries(Array.from({ length: 12 }, (_, note) => [`correctionNote${note}`, Number(allowed.includes(note))]));
const parameters = values => Object.fromEntries(Object.entries({
  enabled: 0, semitones: -12, cents: 0, mix: 1,
  correctionEnabled: 1, correctionAmount: 1, correctionSpeed: 0.005,
  ...values,
}).map(([key, value]) => [key, Float32Array.of(value)]));

function render(channels, settings = {}, rate = RATE, blockSize = 128, shifter = new PitchShifter(rate)) {
  const output = channels.map(channel => new Float32Array(channel.length));
  const fixedParameters = typeof settings === 'function' ? null : parameters(settings);
  for (let start = 0; start < output[0].length; start += blockSize) {
    const end = Math.min(start + blockSize, output[0].length);
    const current = fixedParameters || parameters(settings(start, shifter));
    shifter.process(channels.map(channel => channel.subarray(start, end)), output.map(channel => channel.subarray(start, end)), current);
  }
  return { output, shifter };
}

// Measure the rendered waveform independently of detector/ratio telemetry.
// Goertzel over a Hann window is cheap enough for a cents-based peak scan.
function spectrum(signal, rate = RATE, start = Math.max(0, signal.length - rate * 1.25), frames = signal.length - start) {
  const stride = Math.max(1, Math.floor(rate / 6000));
  const count = Math.floor(frames / stride), analysisRate = rate / stride;
  const samples = Float64Array.from({ length: count }, (_, frame) => signal[Math.floor(start) + frame * stride]
    * (0.5 - 0.5 * Math.cos(TAU * frame / (count - 1))));
  const magnitude = frequency => {
    const coefficient = 2 * Math.cos(TAU * frequency / analysisRate);
    let previous = 0, previous2 = 0;
    for (const sample of samples) {
      const next = sample + coefficient * previous - previous2;
      previous2 = previous; previous = next;
    }
    return Math.sqrt(Math.max(0, previous ** 2 + previous2 ** 2 - coefficient * previous * previous2)) * 4 / count;
  };
  const peak = expected => {
    let frequency = expected, amplitude = -1;
    for (let halfCent = -100; halfCent <= 100; halfCent++) {
      const candidate = expected * 2 ** (halfCent * 0.5 / 1200), measured = magnitude(candidate);
      if (measured > amplitude) { frequency = candidate; amplitude = measured; }
    }
    return { frequency, amplitude, cents: centsFrom(frequency, expected) };
  };
  return { magnitude, peak };
}

function assertTuned(signal, expected, rate = RATE, minimumAmplitude = 0.025) {
  const measured = spectrum(signal, rate).peak(expected);
  assert.ok(Math.abs(measured.cents) <= 5 && measured.amplitude > minimumAmplitude,
    `Expected an audible ${expected} Hz target within 5 cents; measured ${JSON.stringify(measured)}`);
  return measured;
}

function crossingFrequency(signal, start, end, rate = RATE) {
  let first = 0, last = 0, count = 0;
  for (let frame = Math.max(1, start); frame < end; frame++) {
    if (signal[frame - 1] > 0 || signal[frame] <= 0) continue;
    const position = frame - 1 - signal[frame - 1] / (signal[frame] - signal[frame - 1]);
    if (count++ === 0) first = position;
    last = position;
  }
  return count > 1 ? (count - 1) * rate / (last - first) : 0;
}

test('correction starts disabled with all twelve pitch classes available', () => {
  const shifter = new PitchShifter(RATE);
  assert.equal(shifter.correction.enabled, false);
  assert.equal(shifter.correction.allowed, 4095);
  const input = sine(noteFrequency(69.3), 0.5), output = [new Float32Array(input.length)];
  shifter.process([input], output, { enabled: Float32Array.of(0) });
  assert.deepEqual(output[0], input, 'legacy callers without correction parameters retain exact immediate dry');
});

test('chromatic correction tunes rendered original audio across guitar and voice octaves', t => {
  for (const [targetNote, detune] of [[40, 0.31], [57, 0.29], [69, -0.31], [81, 0.36]]) {
    const inputFrequency = noteFrequency(targetNote + detune), target = noteFrequency(targetNote);
    const output = render([sine(inputFrequency)]).output[0];
    const measured = assertTuned(output, target);
    t.diagnostic(`${inputFrequency.toFixed(3)} → ${measured.frequency.toFixed(3)} Hz (${measured.cents.toFixed(2)} cents)`);
    if (Math.abs(inputFrequency - target) > 3) {
      const analysis = spectrum(output);
      assert.ok(analysis.magnitude(inputFrequency) < analysis.magnitude(target) * 0.15,
        'fully wet correction must remove the resolved detuned fundamental');
    }
  }
});

test('allowed notes apply in every octave and describe the heard pitch after manual transpose', () => {
  for (const [sourceNote, expectedNote, allowedNote, semitones, cents] of [
    [69.2, 67, 7, 0, 0], [59.8, 60, 0, 0, 0], [72.2, 71, 11, 0, 0],
    [64.8, 60, 0, 0, 0], [68.8, 81, 9, 12, 0], [69.3, 55, 7, -12, 0],
    [69.3, 72, 0, 3, 0], [69.3, 64, 4, -7, 37],
  ]) {
    const output = render([sine(noteFrequency(sourceNote))], {
      ...notes(allowedNote), enabled: Number(semitones !== 0 || cents !== 0), semitones, cents,
    }).output[0];
    assertTuned(output, noteFrequency(expectedNote));
  }
});

test('exact target ties choose the lower note and obey disabled keys across octave wrap', () => {
  const controller = new PitchCorrection(RATE);
  controller.setParameters(true, 1, 0.005, 4095);
  for (const note of [35, 59, 69, 83]) assert.equal(controller._nearestNote(note + 0.5), note);
  controller.setParameters(true, 1, 0.005, 1 << 0);
  assert.equal(controller._nearestNote(66), 60, 'C-only tritone tie chooses preceding C');
  assert.equal(controller._nearestNote(71.8), 72, 'B/C wrap chooses next octave C');
  controller.setParameters(true, 1, 0.005, 1 << 11);
  assert.equal(controller._nearestNote(72.2), 71, 'C/B wrap chooses preceding octave B');
});

test('Amount controls pitch depth while Pitch blend mixes dry and corrected audio', () => {
  const sourceFrequency = noteFrequency(69.4), input = sine(sourceFrequency);
  const halfway = render([input], { ...notes(9), correctionAmount: 0.5 }).output[0];
  assertTuned(halfway, noteFrequency(69.2));
  const blended = render([input], { ...notes(9), mix: 0.5 }).output[0];
  const analysis = spectrum(blended);
  assert.ok(analysis.magnitude(sourceFrequency) > 0.06, 'half blend retains original pitch');
  assert.ok(analysis.magnitude(440) > 0.04, 'half blend retains corrected pitch');
  assert.deepEqual(render([input], { mix: 0 }).output[0], input, 'zero blend is exact immediate dry');
});

test('disabled, zero-amount, and all-off keyboards preserve existing manual transposition', () => {
  const input = Float32Array.from(sine(223.7, 0.8), (value, frame) => value + 0.1 * Math.sin(TAU * 337.1 * frame / RATE));
  for (const enabled of [0, 1]) {
    const common = { enabled, semitones: -7, cents: 37, mix: 0.43 };
    const expected = render([input], { ...common, correctionEnabled: 0 }).output[0];
    for (const disabled of [{ correctionEnabled: 0 }, { correctionAmount: 0 }, notes()])
      assert.deepEqual(render([input], { ...common, ...disabled }).output[0], expected);
    if (!enabled) assert.deepEqual(expected, input);
  }
});

test('disabling correction during playback returns to the retained manual interval', () => {
  const inputFrequency = noteFrequency(69.3), input = sine(inputFrequency, 2.4);
  for (const disabled of [{ correctionEnabled: 0 }, { correctionAmount: 0 }, notes()]) {
    const output = render([input], start => ({
      enabled: 1, semitones: -12, ...notes(9), ...(start >= RATE * 0.6 ? disabled : {}),
    })).output[0];
    assertTuned(output, inputFrequency / 2);
  }
  const shifter = new PitchShifter(RATE);
  render([sine(inputFrequency, 0.3)], {}, RATE, 128, shifter);
  const resumed = render([input], { correctionEnabled: 0 }, RATE, 128, shifter).output[0];
  assert.deepEqual(resumed, input, 'browser correction disable keeps the immediate dry convention');
});

test('retune speed changes the audible transition after a keyboard edit without changing delay', t => {
  const results = [0.005, 0.3].map(correctionSpeed => render([sine(440, 1.8)], (start, shifter) => {
    assert.equal(shifter.latencyFrames, 2048);
    return { correctionSpeed, ...(start >= 28800 ? notes(0) : notes(9)) };
  }).output[0]);
  const fast = crossingFrequency(results[0], 40800, 45600), slow = crossingFrequency(results[1], 40800, 45600);
  assert.ok(Math.abs(centsFrom(fast, noteFrequency(72))) < 5, `fast target did not settle: ${fast}`);
  assert.ok(slow > 450 && slow < fast - 15, `slow retune should still be transitioning: ${slow} versus ${fast}`);
  for (const output of results) assert.ok(output.every(value => Number.isFinite(value) && Math.abs(value) <= 0.300001));
  t.diagnostic(`250–350 ms after note edit: fast ${fast.toFixed(3)} Hz; slow ${slow.toFixed(3)} Hz; target ${noteFrequency(72).toFixed(3)} Hz`);
});

test('target hysteresis resists midpoint chatter then releases to the closer allowed note', () => {
  let phase = 0;
  const input = Float32Array.from({ length: 172800 }, (_, frame) => {
    const note = frame < 57600 ? 69.4 : frame < 115200 ? 69.53 : 69.6;
    phase += TAU * noteFrequency(note) / RATE;
    return 0.3 * Math.sin(phase);
  });
  const output = render([input]).output[0];
  for (const start of [24000, 81600]) {
    const analysis = spectrum(output, RATE, start, 24000);
    assert.ok(analysis.magnitude(440) > analysis.magnitude(noteFrequency(70)) * 10, 'target chattered inside the preference band');
  }
  const released = spectrum(output, RATE, 139200, 24000);
  assert.ok(released.magnitude(noteFrequency(70)) > released.magnitude(440) * 10, 'hysteresis stuck outside its preference band');
});

test('harmonic guitar-like input keeps a corrected fundamental and harmonic structure', () => {
  const sourceFrequency = noteFrequency(52.36), target = noteFrequency(52);
  const input = Float32Array.from({ length: RATE * 2 }, (_, frame) => [0.045, 0.16, 0.10, 0.06].reduce(
    (value, amplitude, harmonic) => value + amplitude * Math.sin(TAU * sourceFrequency * (harmonic + 1) * frame / RATE), 0,
  ));
  const output = render([input]).output[0];
  assertTuned(output, target, RATE, 0.015);
  assertTuned(output, target * 2, RATE, 0.04);
  assertTuned(output, target * 3, RATE, 0.025);
});

test('silence, sub-threshold tones, and unpitched noise do not trigger correction', () => {
  let seed = 0x54e71a92;
  const noise = Float32Array.from({ length: RATE * 0.6 }, () => {
    seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0;
    return 0.2 * (seed / 4294967296 - 0.5);
  });
  for (const input of [new Float32Array(24000), sine(448, 0.6, RATE, 0.0001), noise]) {
    const result = render([input]);
    assert.deepEqual(result.output[0], input);
    assert.equal(result.shifter.correction.hasPitch, false);
  }
  const active = new PitchShifter(RATE);
  render([sine(448, 0.4)], {}, RATE, 128, active);
  const silent = render([new Float32Array(RATE / 2)], {}, RATE, 128, active).output[0];
  assert.ok(silent.subarray(RATE / 4).every(value => value === 0), 'silence flushes prior correction history');
});

test('anti-phase stereo remains tuned and channel-isolated without a detector cancellation', () => {
  const left = sine(noteFrequency(69.3)), right = Float32Array.from(left, value => -value);
  const output = render([left, right]).output;
  assertTuned(output[0], 440); assertTuned(output[1], 440);
  for (let frame = 0; frame < left.length; frame++)
    assert.ok(Math.abs(output[0][frame] + output[1][frame]) < 5e-7, 'correction changed the stereo polarity relationship');
  const silence = new Float32Array(left.length);
  const leftOnly = render([left, silence]).output, rightOnly = render([silence, right]).output;
  assertTuned(leftOnly[0], 440); assertTuned(rightOnly[1], 440);
  assert.ok(leftOnly[1].every(value => value === 0) && rightOnly[0].every(value => value === 0));
});

test('independent correction instances retain different allowed-note sets', () => {
  const input = sine(noteFrequency(69.2));
  const instances = [new PitchShifter(RATE), new PitchShifter(RATE)];
  const output = instances.map(() => [new Float32Array(input.length)]);
  const settings = [parameters(notes(9)), parameters(notes(0))];
  for (let start = 0; start < input.length; start += 128) {
    const end = Math.min(start + 128, input.length);
    for (let side = 0; side < 2; side++) instances[side].process([input.subarray(start, end)], [output[side][0].subarray(start, end)], settings[side]);
  }
  assertTuned(output[0][0], 440); assertTuned(output[1][0], noteFrequency(72));
});

test('correction stays in tune at 44.1/48/96 kHz with the existing fixed processing window', () => {
  for (const rate of [44100, 48000, 96000]) {
    const result = render([sine(noteFrequency(64.29), 2, rate)], {}, rate, 137);
    assertTuned(result.output[0], noteFrequency(64), rate);
    assert.equal(result.shifter.latencyFrames, rate === 96000 ? 4096 : 2048);
  }
});

test('odd and single-sample process block boundaries do not change corrected audio', () => {
  const input = sine(noteFrequency(69.3), 0.6), settings = { enabled: 1, semitones: -7, cents: 37, ...notes(0, 4, 7) };
  const expected = render([input], settings).output[0];
  for (const blockSize of [1, 33, 137, 511, 2048])
    assert.deepEqual(render([input], settings, RATE, blockSize).output[0], expected);
});

test('a-rate blend automation can select exact dry samples while correction is active', () => {
  const shifter = new PitchShifter(RATE);
  render([sine(448, 0.4)], {}, RATE, 128, shifter);
  const input = sine(448, 128 / RATE), output = [new Float32Array(128)];
  const settings = parameters({});
  settings.mix = Float32Array.from({ length: 128 }, (_, frame) => frame < 32 || frame >= 96 ? 0 : 1);
  shifter.process([input], output, settings);
  assert.deepEqual(output[0].subarray(0, 32), input.subarray(0, 32));
  assert.deepEqual(output[0].subarray(96), input.subarray(96));
  assert.ok(output[0].every(value => Number.isFinite(value) && Math.abs(value) <= 0.300001));
});

test('nonfinite inputs and correction settings remain bounded', () => {
  const input = sine(448, 0.6);
  input[0] = NaN; input[17] = Infinity; input[29] = -Infinity;
  const output = render([input], {
    correctionAmount: NaN, correctionSpeed: Infinity, correctionNote0: NaN, correctionNote9: Infinity,
  }).output[0];
  assert.ok(output.every(value => Number.isFinite(value) && Math.abs(value) <= 0.300001));
  const silentOutput = [new Float32Array(128)];
  new PitchShifter(RATE).process([], silentOutput, parameters({}));
  assert.ok(silentOutput[0].every(value => value === 0));
});

test('input monitoring detects disabled and excluded notes without changing any audio or waking the FFT', () => {
  const input = sine(435, 0.3);
  for (const settings of [{ correctionEnabled: 0 }, { correctionAmount: 0 }, notes(), { mix: 0 }]) {
    const monitor = new PitchShifter(RATE); monitor.setMonitorEnabled(true);
    const actual = render([input], settings, RATE, 128, monitor);
    assert.deepEqual(actual.output, render([input], settings).output);
    assert.equal(monitor.active, false);
    assert.ok(Math.abs(monitor.pitchReading().frequency - 435) < 0.5);
    assert.ok(monitor.pitchReading().confidence >= 0.92);
    assert.equal(monitor.pitchReading().targetNote, -1);
    monitor.setMonitorEnabled(false);
    assert.deepEqual(monitor.pitchReading(), { frequency: 0, confidence: 0, targetNote: -1 });
    if (!monitor.correction.armed) {
      monitor.setMonitorEnabled(true);
      assert.deepEqual(monitor.pitchReading(), { frequency: 0, confidence: 0, targetNote: -1 }, 'reopening requires fresh analysis');
    }
  }
});

test('monitor input stays on the excluded note while target follows allowed notes and transposition', () => {
  const monitor = new PitchShifter(RATE); monitor.setMonitorEnabled(true);
  const input = sine(435, 0.3);
  render([input], {}, RATE, 128, monitor);
  assert.equal(Math.round(69 + 12 * Math.log2(monitor.pitchReading().frequency / 440)), 69);
  assert.equal(monitor.pitchReading().targetNote, 69);
  render([input], { correctionNote9: 0 }, RATE, 128, monitor);
  assert.equal(monitor.pitchReading().targetNote, 68);
  assert.ok(Math.abs(monitor.pitchReading().frequency - 435) < 0.5);
  render([input], { enabled: 1, semitones: 7, correctionNote4: 0 }, RATE, 128, monitor);
  assert.equal(monitor.pitchReading().targetNote, 75);
  assert.ok(Math.abs(monitor.pitchReading().frequency - 435) < 0.5, 'input meter precedes manual transpose');
  render([new Float32Array(RATE / 5)], {}, RATE, 128, monitor);
  assert.deepEqual(monitor.pitchReading(), { frequency: 0, confidence: 0, targetNote: -1 });
});

test('showing or hiding the monitor during active correction leaves rendered audio unchanged', () => {
  const input = sine(448, 0.35), reference = new PitchShifter(RATE), monitor = new PitchShifter(RATE);
  const referenceOutput = new Float32Array(128), actual = new Float32Array(128), settings = parameters({});
  for (let start = 0; start + 128 <= input.length; start += 128) {
    monitor.setMonitorEnabled(start % 256 === 0);
    const block = input.subarray(start, start + 128);
    reference.process([block], [referenceOutput], settings);
    monitor.process([block], [actual], settings);
    assert.deepEqual(actual, referenceOutput);
  }
});
