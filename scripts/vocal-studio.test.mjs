import test from 'node:test';
import assert from 'node:assert/strict';
import { once } from 'node:events';
import { Worker } from 'node:worker_threads';
import { renderVocal, encodeWav, testPhrase } from '../dist/amps/vocals/render.js';
import { DEFAULTS, PRESETS, normalizeSettings, applyPreset, noteMask, toggleNote } from '../dist/amps/vocals/settings.js';

const fast = { yieldControl: async () => {} };
const tone = (rate, hz, seconds = 1) => Float32Array.from({ length: Math.round(rate * seconds) }, (_, i) => .2 * Math.sin(2 * Math.PI * hz * i / rate));
const rms = samples => Math.sqrt(samples.reduce((sum, sample) => sum + sample * sample, 0) / samples.length);
function fundamental(samples, rate, minimum, maximum) {
  let best = 0, frequency = 0;
  for (let f = minimum; f <= maximum; f += .25) {
    let real = 0, imaginary = 0;
    for (let i = 0; i < samples.length; i++) {
      const window = .5 - .5 * Math.cos(2 * Math.PI * i / (samples.length - 1));
      real += samples[i] * window * Math.cos(2 * Math.PI * f * i / rate);
      imaginary += samples[i] * window * Math.sin(2 * Math.PI * f * i / rate);
    }
    const power = real * real + imaginary * imaginary;
    if (power > best) { best = power; frequency = f; }
  }
  return frequency;
}

test('sound presets preserve song key, scale, custom notes and output', () => {
  const settings = { ...DEFAULTS, root: 7, scale: 5, notes: 0x095, output: -7 };
  for (let i = 0; i < PRESETS.length; i++) {
    const next = applyPreset(settings, i);
    for (const key of ['root', 'scale', 'notes', 'output']) assert.equal(next[key], settings[key]);
    assert.notEqual(next, settings);
  }
});
test('key rotation and note edits retain the effective scale', () => {
  const major = { ...DEFAULTS, root: 2, scale: 1 };
  assert.equal(noteMask(major), [2, 4, 6, 7, 9, 11, 1].reduce((mask, note) => mask | 1 << note, 0));
  const custom = toggleNote(major, 6);
  assert.equal(custom.scale, 5); assert.equal(noteMask(custom), noteMask(major) ^ 1 << 6);
  assert.equal(noteMask({ ...DEFAULTS, scale: 5, notes: 0 }), 0);
  assert.equal(noteMask({ ...DEFAULTS, root: 11 }), 4095);
});
test('saved settings reject nonnumeric, nonfinite and out-of-range values', () => {
  const settings = normalizeSettings({ mix: 300, output: NaN, character: 1.8, root: -1, notes: Infinity, amount: '75' });
  assert.equal(settings.mix, 100); assert.equal(settings.output, 0); assert.equal(settings.character, 2);
  assert.equal(settings.root, 0); assert.equal(settings.notes, 4095); assert.equal(settings.amount, DEFAULTS.amount);
});

for (const rate of [44100, 48000, 96000]) test(`dry stereo renders preserve every sample, polarity and clip boundary at ${rate} Hz`, async () => {
  const left = tone(rate, 227, .31), right = Float32Array.from(left, value => -value * .7);
  left[0] = .61; right[right.length - 1] = -.73;
  const result = await renderVocal([left, right], rate, { ...DEFAULTS, tune: false, mix: 0 }, fast);
  assert.deepEqual(result.channels[0], left);
  // Positive and negative IEEE zero represent the same silent audio sample.
  assert.ok(result.channels[1].every((sample, index) => sample === right[index]));
  assert.equal(result.latencyFrames, rate === 96000 ? 4096 : 2048);
  assert.equal(result.peak, Math.abs(right[right.length - 1]));
});
test('no enabled notes means an exact dry path even when tuning is enabled', async () => {
  const input = tone(48000, 227, .3);
  const result = await renderVocal([input], 48000, { ...DEFAULTS, scale: 5, notes: 0 }, fast);
  assert.deepEqual(result.channels[0], input);
  assert.ok(result.readings.every(reading => reading.target === -1));
});
test('hard tuning converges on an allowed note and reports input and target separately', async () => {
  const input = tone(48000, 227, 1.2);
  const result = await renderVocal([input], 48000, { ...DEFAULTS, amount: 100, retune: 5, scale: 5, notes: 1 << 9 }, fast);
  const detected = fundamental(result.channels[0].subarray(24000, 48000), 48000, 215, 233);
  assert.ok(Math.abs(detected - 220) < .8, `Expected A3, got ${detected} Hz`);
  const reading = result.readings.at(-2);
  assert.ok(Math.abs(reading.frequency - 227) < .7); assert.equal(reading.target, 57);
  assert.equal(result.channels[0].length, input.length);
});
test('the synth follows the corrected note, then applies its octave', async () => {
  const result = await renderVocal([tone(48000, 227, 1.2)], 48000,
    { ...DEFAULTS, amount: 100, retune: 5, scale: 5, notes: 1 << 9, mix: 100, character: 3, octave: -1 }, fast);
  const detected = fundamental(result.channels[0].subarray(24000, 48000), 48000, 105, 117);
  assert.ok(Math.abs(detected - 110) < .7, `Expected A2, got ${detected} Hz`);
  assert.ok(rms(result.channels[0].subarray(24000, 48000)) > .01);
});
test('unvoiced noise does not sustain a synth note after the vocal releases', async () => {
  const input = tone(48000, 220, 1.5); let seed = 19;
  for (let i = 24000; i < input.length; i++) { seed = (seed * 1664525 + 1013904223) >>> 0; input[i] = (seed / 4294967296 - .5) * .3; }
  const result = await renderVocal([input], 48000, { ...DEFAULTS, mix: 100 }, fast);
  assert.ok(rms(result.channels[0].subarray(10000, 20000)) > .01);
  assert.ok(rms(result.channels[0].subarray(60000)) < .00001);
  assert.equal(result.readings.at(-1).frequency, 0);
});
test('output gain reports clipping without silently changing the performance', async () => {
  const input = tone(48000, 220, .3); input[101] = .9;
  const result = await renderVocal([input], 48000, { ...DEFAULTS, tune: false, output: 6 }, fast);
  assert.ok(result.peak > 1); assert.ok(Math.abs(result.channels[0][101] - .9 * 10 ** .3) < 1e-6);
});
test('WAV output has exact interleaving, format, length and bounded PCM values', () => {
  const bytes = encodeWav([Float32Array.of(-1, 0, 1), Float32Array.of(.5, NaN, 2)], 48000), view = new DataView(bytes);
  assert.equal(bytes.byteLength, 56); assert.equal(view.getUint32(4, true), 48);
  assert.equal(view.getUint16(20, true), 1); assert.equal(view.getUint16(22, true), 2);
  assert.equal(view.getUint32(24, true), 48000); assert.equal(view.getUint32(28, true), 192000);
  assert.equal(view.getUint16(34, true), 16); assert.equal(view.getUint32(40, true), 12);
  assert.deepEqual(Array.from({ length: 6 }, (_, i) => view.getInt16(44 + i * 2, true)), [-32768, 16384, 0, 0, 32767, 32767]);
});
test('render cancellation yields control without publishing an incomplete clip', async () => {
  let cancelled = false, maximum = 0;
  const result = await renderVocal([tone(48000, 220)], 48000, DEFAULTS, {
    cancelled: () => cancelled, yieldControl: async () => { cancelled = true; }, progress: value => { maximum = Math.max(maximum, value); },
  });
  assert.equal(result, null); assert.ok(maximum < 1);
});
test('invalid input is rejected before large render allocations', async () => {
  for (const channels of [[], [new Float32Array(0)], [new Float32Array(5), new Float32Array(6)], [new Float32Array(1440001)]]) {
    await assert.rejects(renderVocal(channels, 8000, DEFAULTS), /mono or stereo/);
  }
});
test('synthetic test phrase is deterministic, labeled by the caller, and contains trackable tones and breaks', () => {
  const { channels: [first], sampleRate } = testPhrase(8000);
  assert.equal(first.length, 64000); assert.equal(sampleRate, 8000);
  assert.deepEqual(first, testPhrase(8000).channels[0]);
  assert.ok(rms(first.subarray(1000, 4000)) > .03);
  assert.ok(rms(first.subarray(7700, 7900)) < 1e-6);
});
test('a worker discards a superseded render and the old imported source', async () => {
  const worker = new Worker(`
    const { parentPort, workerData } = require('node:worker_threads');
    globalThis.self = { postMessage: (message, transfer) => parentPort.postMessage(message, transfer) };
    import(workerData).then(() => { parentPort.on('message', data => self.onmessage({ data })); parentPort.postMessage({type:'ready'}); });
  `, { eval: true, workerData: new URL('../dist/amps/vocals/worker.js', import.meta.url).href });
  try {
    await once(worker, 'message');
    const completed = [];
    const final = new Promise((resolve, reject) => {
      const timeout = setTimeout(() => reject(new Error('Worker timeout')), 10000);
      worker.on('error', reject);
      worker.on('message', message => {
        if (message.type === 'progress' && message.id === 1) {
          worker.postMessage({ type: 'load', sourceId: 2, sampleRate: 48000, channels: [tone(48000, 330, .15)] });
          worker.postMessage({ type: 'render', sourceId: 2, id: 2, settings: { ...DEFAULTS, tune: false } });
        }
        if (message.type === 'done') { completed.push(message); if (message.id === 2) { clearTimeout(timeout); resolve(message); } }
        if (message.type === 'error') { clearTimeout(timeout); reject(new Error(message.message)); }
      });
    });
    worker.postMessage({ type: 'load', sourceId: 1, sampleRate: 48000, channels: [tone(48000, 220, 3)] });
    worker.postMessage({ type: 'render', sourceId: 1, id: 1, settings: DEFAULTS });
    const result = await final;
    assert.equal(completed.length, 1); assert.equal(result.sourceId, 2);
    assert.deepEqual(result.channels[0], tone(48000, 330, .15));
  } finally { await worker.terminate(); }
});
