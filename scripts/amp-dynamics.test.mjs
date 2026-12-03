import test from 'node:test';
import assert from 'node:assert/strict';
import { DEFAULT_DYNAMICS, normalizeDynamics } from '../dist/amps/playground/dynamics.js';
import { LinkedNoiseGate } from '../dist/amps/playground/gate-dsp.js';

const RATE = 48000;
function render(channels, settings = {}, rate = RATE) {
  const gate = new LinkedNoiseGate(rate);
  const values = normalizeDynamics({ gate: settings }).gate;
  const parameters = Object.fromEntries(Object.entries(values).map(([key, value]) => [key, new Float32Array([key === 'enabled' ? Number(value) : value])]));
  const output = channels.map(channel => new Float32Array(channel.length));
  for (let start = 0; start < channels[0].length; start += 128) {
    const end = Math.min(start + 128, channels[0].length);
    gate.process(channels.map(channel => channel.subarray(start, end)), output.map(channel => channel.subarray(start, end)), parameters);
  }
  return { output, gate };
}

test('dynamics normalization migrates old tones, clamps limits, and returns isolated snapshots', () => {
  for (const value of [null, [], 2, 'invalid', undefined, { compressor: [] }, { gate: Infinity }]) assert.deepEqual(normalizeDynamics(value), DEFAULT_DYNAMICS);
  assert.deepEqual(normalizeDynamics({ compressor: { threshold: NaN, enabled: 'false', ratio: Infinity }, gate: { threshold: '-40', enabled: 0 } }), DEFAULT_DYNAMICS);
  const clamped = normalizeDynamics({ compressor: { threshold: -999, ratio: 500, attack: 0, release: 5, makeup: 99 }, gate: { threshold: 1, attack: 5, hold: -1, release: 0 } });
  assert.deepEqual(clamped.compressor, { enabled: true, threshold: -60, ratio: 20, attack: 0.001, release: 1, makeup: 18 });
  assert.deepEqual(clamped.gate, { enabled: true, threshold: -15, attack: 0.05, hold: 0, release: 0.02 });
  const first = normalizeDynamics(), second = normalizeDynamics();
  first.gate.enabled = false; first.compressor.threshold = -40;
  assert.deepEqual(second, DEFAULT_DYNAMICS);
});

test('sustained sub-threshold noise is suppressed while disabled gate is transparent', () => {
  const signal = Float32Array.from({ length: RATE / 2 }, (_, index) => Math.sin(index * 2.31) * 0.0001);
  const gated = render([signal]).output[0];
  assert.ok(gated.every(value => value === 0), 'the gate should never open for sustained low noise');
  const bypassed = render([signal], { enabled: false }).output[0];
  assert.deepEqual(bypassed, signal);
});

test('the envelope gate opens smoothly, holds through the end of a note, then releases', () => {
  const signal = Float32Array.from({ length: RATE * 0.8 }, (_, index) => index < RATE * 0.12 ? 0.2 : 0.00003);
  const output = render([signal], { threshold: -40, attack: 0.01, hold: 0.08, release: 0.05 }).output[0];
  const gainAt = seconds => output[Math.floor(seconds * RATE)] / signal[Math.floor(seconds * RATE)];
  assert.ok(gainAt(0.001) > 0.01 && gainAt(0.001) < 0.3, 'attack must not jump instantaneously to full gain');
  assert.ok(gainAt(0.06) > 0.99, 'a sustained note should pass after attack');
  assert.ok(gainAt(0.2) > 0.9, 'hold keeps the gate open briefly after the note');
  assert.ok(gainAt(0.6) < 0.005, 'release eventually suppresses the remaining noise');
  let previousGain = 0;
  for (let index = 0; index < output.length; index++) {
    const gain = output[index] / signal[index];
    assert.ok(Number.isFinite(gain) && gain >= 0 && gain <= 1.000001);
    assert.ok(Math.abs(gain - previousGain) < 0.003, 'gain smoothing should not produce abrupt sample jumps');
    previousGain = gain;
  }
});

test('hysteresis prevents chattering between open and close thresholds', () => {
  const signal = Float32Array.from({ length: RATE * 0.6 }, (_, index) => index < RATE * 0.1 ? 0.02 : 0.008);
  const heldOpen = render([signal], { threshold: -40, hold: 0, attack: 0.001, release: 0.02 }).output[0];
  assert.ok(heldOpen.at(-1) / signal.at(-1) > 0.99, 'an open gate should stay open inside its hysteresis band');
  const insideBand = new Float32Array(RATE / 2).fill(0.008);
  assert.ok(render([insideBand], { threshold: -40 }).output[0].every(value => value === 0), 'the same level should not open a closed gate');
});

test('stereo linking applies identical gain when only one channel crosses the threshold', () => {
  const left = new Float32Array(RATE / 4).fill(0.0001);
  const right = new Float32Array(RATE / 4).fill(0.1);
  const { output } = render([left, right], { threshold: -40 });
  for (let index = 0; index < left.length; index++) assert.ok(Math.abs(output[0][index] / left[index] - output[1][index] / right[index]) < 2e-7);
  assert.ok(output[0].at(-1) > 0.000099, 'quiet stereo channel should remain with the loud channel');
});

test('non-finite source samples cannot poison the detector or output', () => {
  const signal = new Float32Array(512).fill(0.1); signal[100] = NaN; signal[200] = Infinity;
  const { output, gate } = render([signal], { enabled: false });
  assert.ok(output[0].every(Number.isFinite));
  assert.ok(Number.isFinite(gate.envelope));
});
