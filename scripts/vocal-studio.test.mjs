import test from 'node:test';
import assert from 'node:assert/strict';
import { once } from 'node:events';
import { Worker } from 'node:worker_threads';
import { readFile } from 'node:fs/promises';
import { createHash } from 'node:crypto';
import { DEMO, decodeDemo } from '../dist/amps/vocals/demo.js';
import { renderVocal, encodeWav, testPhrase } from '../dist/amps/vocals/render.js';
import { DEFAULTS, PRESETS, normalizeSettings, applyPreset, noteMask, toggleNote, tuningResponse, migrateLegacySettings } from '../dist/amps/vocals/settings.js';
import { isPlaybackShortcut } from '../dist/amps/vocals/keyboard.js';
import { NoteAnchor } from '../dist/amps/playground/note-anchor.js';
import { PitchCorrection } from '../dist/amps/playground/correction-dsp.js';
import { hz, melody, validateScore } from '../dist/amps/vocals/score.js';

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

test('sound presets preserve song key, scale, custom notes, anchoring and output', () => {
  const settings = { ...DEFAULTS, root: 7, scale: 5, notes: 0x095, output: -7, anchor: 1, anchorWindow: 140 };
  for (let i = 0; i < PRESETS.length; i++) {
    const next = applyPreset(settings, i);
    for (const key of ['root', 'scale', 'notes', 'output', 'anchor', 'anchorWindow']) assert.equal(next[key], settings[key]);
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
  assert.equal(normalizeSettings({}).anchor, 0, 'Old saved sounds must remain unchanged');
  assert.equal(normalizeSettings({ anchor: 50, anchorWindow: 1 }).anchor, 2);
  assert.equal(normalizeSettings({ anchorWindow: 1 }).anchorWindow, 40);
  assert.equal(normalizeSettings({ anchorWindow: Infinity }).anchorWindow, 100);
});

test('early-note anchoring rejects a brief opening glitch and ignores a long drifting tail', () => {
  const anchor = new NoteAnchor(); anchor.configure(1, .1);
  anchor.observe(59, 4095, .2, .01);
  for (let n = 0; n < 11; n++) anchor.observe(57.1, 4095, .2, .01);
  assert.equal(anchor.note, 57, 'The opening median must reject a short pitch error');
  for (let n = 0; n < 100; n++) anchor.observe(57.1 - n / 50, 4095, .2, .01);
  assert.equal(anchor.note, 57, 'A long tail must not choose a new destination');
  for (let n = 0; n < 3; n++) anchor.observe(NaN, 4095, 0, .01);
  assert.equal(anchor.note, 57, 'A short tracker dropout must not discard the anchor');
  for (let n = 0; n < 4; n++) anchor.observe(NaN, 4095, 0, .01);
  assert.equal(anchor.note, -1, 'A vocal break must release the anchor');
  for (let n = 0; n < 12; n++) anchor.observe(60.1, 4095, .2, .01);
  assert.equal(anchor.note, 60, 'The next phrase must acquire its own note');
});

test('the runs option accepts a stable new note but ignores a brief or fading scoop', () => {
  const anchor = new NoteAnchor(); anchor.configure(2, .1);
  const sing = (midi, frames, level = .2) => { for (let n = 0; n < frames; n++) anchor.observe(midi, 4095, level, .01); };
  sing(57.1, 12); sing(59.1, 8); sing(57.1, 10);
  assert.equal(anchor.note, 57);
  sing(59.1, 50, .03);
  assert.equal(anchor.note, 57, 'A low-energy tail must not turn into a new note');
  sing(60.1, 20);
  assert.equal(anchor.note, 60, 'A steady legato note must be followed in runs mode');
  anchor.configure(0, .1);
  assert.equal(anchor.observe(57, 4095, .2, .01), -1);
});

test('changing the note mask or bypass clears an obsolete anchor immediately', () => {
  const detector = new PitchCorrection(48000);
  const sing = (settings, samples = 16000) => {
    detector.setParameters(...settings);
    for (let n = 0; n < samples; n++) detector.process(.2 * Math.sin(2 * Math.PI * 220 * n / 48000), 0, 0);
  };
  sing([true, 1, .005, 4095, 1, 1, .1]);
  assert.equal(detector.lockedNote, 57);
  sing([true, 1, .005, 1 << 11, 1, 1, .1]);
  assert.equal(detector.lockedNote, 59);
  sing([false, 1, .005, 4095, 1, 1, .1], 1);
  assert.equal(detector.anchor.note, -1);
  assert.equal(detector.hasCorrection, false);
});

const sungCurve = (rate, seconds, noteAt, levelAt = () => .2) => {
  let phase = 0;
  return Float32Array.from({ length: Math.round(rate * seconds) }, (_, i) => {
    const time = i / rate;
    phase += 2 * Math.PI * 440 * 2 ** ((noteAt(time) - 69) / 12) / rate;
    return levelAt(time) * Math.sin(phase);
  });
};

for (const rate of [44100, 48000, 96000]) test(`anchoring corrects the actual tail to the opening note at ${rate} Hz`, async () => {
  const input = sungCurve(rate, 1.4, t => 57.1 - Math.min(1.1, Math.max(0, t - .35) * 3));
  const settings = { ...DEFAULTS, amount: 100, anchor: 1, anchorWindow: 100 };
  const anchored = await renderVocal([input], rate, settings, fast);
  const free = await renderVocal([input], rate, { ...settings, anchor: 0 }, fast);
  const tail = result => result.channels[0].subarray(Math.round(rate * .85), Math.round(rate * 1.2));
  const heldHz = fundamental(tail(anchored), rate, 201, 226);
  const freeHz = fundamental(tail(free), rate, 201, 226);
  assert.ok(Math.abs(heldHz - 220) < 1, `Held tail should be A3: ${heldHz} Hz`);
  assert.ok(Math.abs(freeHz - 207.65) < 1, `Free tail should have followed G#3: ${freeHz} Hz`);
  assert.ok(anchored.readings.filter(r => r.time > .8).every(r => r.target === 57));
  assert.ok(anchored.readings.filter(r => r.time > .8).every(r => r.frequency < 211), 'Input reading must keep tracking the drift');
  assert.equal(anchored.channels[0].length, input.length);
  assert.ok(anchored.channels[0].every(Number.isFinite));
});

test('anchored rendering reacquires after a consonant gap and supports optional legato runs', async () => {
  const rate = 48000;
  const input = sungCurve(rate, 2, t => t < .8 ? 57.1 : 60.1, t => t >= .65 && t < .8 ? 0 : .2);
  const anchored = await renderVocal([input], rate, { ...DEFAULTS, amount: 100, anchor: 1 }, fast);
  assert.ok(anchored.readings.filter(r => r.time > .35 && r.time < .6).every(r => r.target === 57));
  assert.ok(anchored.readings.filter(r => r.time > 1.2).every(r => r.target === 60));
  const legato = sungCurve(rate, 1.4, t => t < .5 ? 57.1 : 60.1);
  const runs = await renderVocal([legato], rate, { ...DEFAULTS, amount: 100, anchor: 2 }, fast);
  assert.ok(runs.readings.filter(r => r.time > 1).every(r => r.target === 60));
});

test('the synth follows an anchored voice rather than the drifting raw pitch', async () => {
  const rate = 48000;
  const input = sungCurve(rate, 1.4, t => 57.1 - Math.min(1.1, Math.max(0, t - .35) * 3));
  const result = await renderVocal([input], rate, { ...DEFAULTS, amount: 100, anchor: 1, mix: 100, character: 3 }, fast);
  const hz = fundamental(result.channels[0].subarray(45000, 60000), rate, 201, 226);
  assert.ok(Math.abs(hz - 220) < 1, `Synth should follow anchored A3, got ${hz} Hz`);
  const dry = await renderVocal([input], rate, { ...DEFAULTS, anchor: 1, tune: false }, fast);
  assert.deepEqual(dry.channels[0], input);
  const emptyMask = await renderVocal([input], rate, { ...DEFAULTS, anchor: 1, scale: 5, notes: 0 }, fast);
  assert.deepEqual(emptyMask.channels[0], input);
});
test('the old intensity range occupies 0–25%, and hard lock removes retune smoothing', () => {
  assert.deepEqual(tuningResponse({ ...DEFAULTS, amount: 25, retune: 90 }), { depth: 1, hardness: 0, speed: .09 });
  assert.deepEqual(tuningResponse({ ...DEFAULTS, amount: 100, retune: 300 }), { depth: 1, hardness: 1, speed: .0005 });
  assert.equal(tuningResponse({ ...DEFAULTS, amount: 0 }).depth, 0);
  const saved = migrateLegacySettings({ ...DEFAULTS, amount: 80, root: 9, output: -6 });
  assert.equal(saved.amount, 20); assert.equal(saved.root, 9); assert.equal(saved.output, -6);
  assert.equal(saved.hold, 0); assert.equal(saved.release, 45);
  assert.equal(normalizeSettings({ hold: 2000, release: 0 }).hold, 1000);
  assert.equal(normalizeSettings({ release: 0 }).release, 20);
});
test('Space controls playback while preserving typing, note edits and modified shortcuts', () => {
  const event = { code: 'Space', key: ' ', target: { closest: () => null } };
  assert.equal(isPlaybackShortcut(event), true);
  for (const modifier of ['altKey', 'ctrlKey', 'metaKey', 'shiftKey']) assert.equal(isPlaybackShortcut({ ...event, [modifier]: true }), false);
  assert.equal(isPlaybackShortcut({ ...event, code: 'Enter', key: 'Enter' }), false);
  assert.equal(isPlaybackShortcut({ ...event, target: { closest: () => ({}) } }), false);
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
test('maximum intensity flattens rendered vibrato more than the previous fastest full correction', async () => {
  const rate = 48000; let phase = 0;
  const input = Float32Array.from({ length: rate * 3 }, (_, i) => {
    const frequency = 220 * 2 ** ((30 + 18 * Math.sin(i / rate * 2 * Math.PI * 5)) / 1200);
    phase += 2 * Math.PI * frequency / rate; return .2 * Math.sin(phase);
  });
  const errors = [];
  for (const amount of [25, 100]) {
    const result = await renderVocal([input], rate, { ...DEFAULTS, amount, retune: 5, scale: 5, notes: 1 << 9 }, fast);
    const x = result.channels[0], cents = []; let previous = null;
    for (let i = rate; i < rate * 2.5; i++) if (x[i - 1] <= 0 && x[i] > 0) {
      const crossing = i - 1 - x[i - 1] / (x[i] - x[i - 1]);
      if (previous !== null) cents.push(1200 * Math.log2(rate / (crossing - previous) / 220));
      previous = crossing;
    }
    assert.ok(cents.length > 300); errors.push(rms(cents));
  }
  assert.ok(errors[1] < errors[0] * .6, `Hard lock did not flatten vibrato: ${errors} cents RMS`);
  assert.ok(errors[1] < 5, `Hard lock left excessive pitch modulation: ${errors[1]} cents RMS`);
});
test('the synth follows the corrected note, then applies its octave', async () => {
  const result = await renderVocal([tone(48000, 227, 1.2)], 48000,
    { ...DEFAULTS, amount: 100, retune: 5, scale: 5, notes: 1 << 9, mix: 100, character: 3, octave: -1 }, fast);
  const detected = fundamental(result.channels[0].subarray(24000, 48000), 48000, 105, 117);
  assert.ok(Math.abs(detected - 110) < .7, `Expected A2, got ${detected} Hz`);
  assert.ok(rms(result.channels[0].subarray(24000, 48000)) > .01);
});
test('synthesis consumes the actual corrected buffer, and the blend contains only those two outputs', async () => {
  const input = tone(48000, 232, 1);
  const settings = { ...DEFAULTS, amount: 100, scale: 5, notes: 1 << 9, character: 3 };
  const voice = await renderVocal([input], 48000, { ...settings, mix: 0 }, fast);
  const synth = await renderVocal([input], 48000, { ...settings, mix: 100 }, fast);
  const cascaded = await renderVocal(voice.channels, 48000, { ...settings, tune: false, mix: 100 }, fast);
  const blend = await renderVocal([input], 48000, { ...settings, mix: 37 }, fast);
  for (let i = 0; i < input.length; i++) {
    assert.ok(Math.abs(synth.channels[0][i] - cascaded.channels[0][i]) < 1e-6, `Synth was not driven by corrected audio at ${i}`);
    assert.ok(Math.abs(blend.channels[0][i] - (voice.channels[0][i] * .63 + synth.channels[0][i] * .37)) < 1e-6, `Unexpected dry layer at ${i}`);
  }
});
test('unvoiced noise does not sustain a synth note after the vocal releases', async () => {
  const input = tone(48000, 220, 1.5); let seed = 19;
  for (let i = 24000; i < input.length; i++) { seed = (seed * 1664525 + 1013904223) >>> 0; input[i] = (seed / 4294967296 - .5) * .3; }
  const result = await renderVocal([input], 48000, { ...DEFAULTS, mix: 100, hold: 0, release: 45 }, fast);
  assert.ok(rms(result.channels[0].subarray(10000, 20000)) > .01);
  assert.ok(rms(result.channels[0].subarray(60000)) < .00001);
  assert.equal(result.readings.at(-1).frequency, 0);
});
test('Note hold bridges a gap, Release controls the tail, and both eventually fall silent', async () => {
  const input = tone(48000, 220, 3); input.fill(0, 24000);
  const render = (hold, release) => renderVocal([input], 48000, { ...DEFAULTS, tune: false, mix: 100, hold, release }, fast);
  const tight = await render(0, 20), held = await render(300, 20), released = await render(0, 240);
  const gap = audio => rms(audio.channels[0].subarray(32000, 35000));
  assert.ok(gap(held) > .02, `Held note dropped out: ${gap(held)}`);
  assert.ok(gap(tight) < .001, `Tight envelope failed to close: ${gap(tight)}`);
  assert.ok(gap(released) > gap(tight) * 10, 'Release did not extend the fade');
  for (const result of [tight, held, released]) assert.ok(rms(result.channels[0].subarray(130000)) < .00001, 'Envelope stuck on');
  const silent = await renderVocal([new Float32Array(48000)], 48000, { ...DEFAULTS, mix: 100, hold: 1000, release: 1200 }, fast);
  assert.equal(rms(silent.channels[0]), 0, 'Hold invented a note without a voiced input');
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

test('the featured demo fetches its own-origin asset and decodes only successful responses', async () => {
  const bytes = new ArrayBuffer(8), decoded = { duration: DEMO.seconds };
  const controller = new AbortController();
  const result = await decodeDemo({ signal: controller.signal,
    fetchAudio: async (url, options) => {
      assert.equal(url.href, new URL(DEMO.file, new URL('../dist/amps/vocals/demo.js', import.meta.url)).href);
      assert.equal(options.signal, controller.signal);
      return { ok: true, arrayBuffer: async () => bytes };
    }, decode: async input => { assert.equal(input, bytes); return decoded; },
  });
  assert.equal(result, decoded);
  let called = false;
  await assert.rejects(decodeDemo({ fetchAudio: async () => ({ ok: false }), decode: async () => { called = true; } }), /demo could not be loaded/);
  assert.equal(called, false);
});
test('canceling a demo download prevents the obsolete audio from decoding', async () => {
  const controller = new AbortController(); let called = false;
  await assert.rejects(decodeDemo({ signal: controller.signal,
    fetchAudio: async () => ({ ok: true, arrayBuffer: async () => { controller.abort(); return new ArrayBuffer(1); } }),
    decode: async () => { called = true; },
  }), { name: 'AbortError' });
  assert.equal(called, false);
});
test('canceling during audio decoding prevents an obsolete demo from replacing a local file', async () => {
  const controller = new AbortController();
  await assert.rejects(decodeDemo({ signal: controller.signal,
    fetchAudio: async () => ({ ok: true, arrayBuffer: async () => new ArrayBuffer(1) }),
    decode: async () => { controller.abort(); return { duration: DEMO.seconds }; },
  }), { name: 'AbortError' });
});

const demoBytes = await readFile(new URL('../dist/amps/vocals/audio/the-first-part-dry-vocal.wav', import.meta.url));
test('artist demo retains stereo, timing and metadata-free PCM framing', () => {
  assert.equal(createHash('sha256').update(demoBytes).digest('hex'), '28b95253b25427d4289923587ca9aa69759c7188231da03a2811bdb3fe03d30b');
  assert.equal(demoBytes.subarray(0, 4).toString(), 'RIFF'); assert.equal(demoBytes.subarray(8, 12).toString(), 'WAVE');
  assert.equal(demoBytes.readUInt16LE(20), 1); assert.equal(demoBytes.readUInt16LE(22), 2);
  assert.equal(demoBytes.readUInt32LE(24), 48000); assert.equal(demoBytes.readUInt16LE(34), 16);
  assert.equal(demoBytes.readUInt32LE(40), demoBytes.length - 44);
  assert.equal((demoBytes.length - 44) / 4 / 48000, DEMO.seconds);
});
const demoChannels = [0, 1].map(channel => Float32Array.from({ length: (demoBytes.length - 44) / 4 }, (_, frame) => demoBytes.readInt16LE(44 + frame * 4 + channel * 2) / 32768));

test('the roll accepts adjacent notes and rejects excess polyphony, duplicates and invalid timing', () => {
  const chord=Array.from({length:8},(_,i)=>({pitch:50+i,start:0,end:1}));
  validateScore([...chord,{pitch:50,start:1,end:2}],2);
  assert.throws(()=>validateScore([...chord,{pitch:60,start:.5,end:1}],2),/eight/);
  assert.throws(()=>validateScore([...chord,chord[0]],2),/overlap/);
  for(const invalid of [{end:NaN},{end:2.2},{start:-1},{pitch:0},{end:.001}])
    assert.throws(()=>validateScore([{...chord[0],...invalid}],2));
});

function amplitude(x,rate,f) {
  let re=0, im=0;
  for(let i=0;i<x.length;i++){
    const v=x[i]*(1-Math.cos(2*Math.PI*i/x.length)), a=2*Math.PI*i*f/rate;
    re+=v*Math.cos(a); im+=v*Math.sin(a);
  }
  return 2*Math.hypot(re,im)/x.length;
}
const robot={vocoder:true,mix:100,tune:false};
test('a roll chord replaces input pitch, rests are silent, and partial blend preserves stereo',async()=>{
  const rate=44100, x=tone(rate,185), y=Float32Array.from(x,v=>-v);
  const task={...fast,score:[48,55].map(pitch=>({pitch,start:.1,end:.9}))};
  const wet=await renderVocal([x,y],rate,robot,task);
  const w=wet.channels[0], mid=w.subarray(10000,30000);
  assert.ok(amplitude(mid,rate,hz(48))>.04);
  assert.ok(amplitude(mid,rate,hz(55))>.04);
  assert.ok(amplitude(mid,rate,185)<.005);
  assert.ok(w.subarray(0,4410).every(v=>v===0));
  assert.ok(w.subarray(39690).every(v=>v===0));
  const blend=await renderVocal([x,y],rate,{...robot,mix:40},task);
  for(let i=0;i<x.length;i++)
    assert.ok(Math.abs(blend.channels[1][i]-(.6*y[i]+.4*w[i]))<1e-6);
});
test('vowel changes move energy between carrier harmonics while the roll holds a single pitch',async()=>{
  const rate=48000, x=tone(rate,200,1);
  for(let i=0;i<x.length;i++) x[i]+=.2*Math.sin(2*Math.PI*(i<24000?600:1600)*i/rate);
  const result=await renderVocal([x],rate,robot,{...fast,score:[{pitch:50,start:0,end:1}]});
  const a=result.channels[0].slice(4000,20000), b=result.channels[0].slice(28000,44000);
  assert.ok(amplitude(a,rate,4*hz(50))>4*amplitude(b,rate,4*hz(50)));
  assert.ok(amplitude(b,rate,11*hz(50))>4*amplitude(a,rate,11*hz(50)));
});
test('automatic vocoder follows the corrected voice, stays silent without input and cancels mid-pass',async()=>{
  const rate=48000, x=tone(rate,232);
  const r=await renderVocal([x],rate,{...robot,tune:true,amount:100,scale:5,notes:1<<9},fast);
  assert.ok(Math.abs(fundamental(r.channels[0].subarray(20000,40000),rate,215,235)-220)<1);
  assert.equal((await renderVocal([new Float32Array(rate)],rate,robot,fast)).peak,0);
  assert.equal((await renderVocal([x],rate,robot,{...fast,score:[]})).peak,0);
  let stop=false;
  assert.equal(await renderVocal([x],rate,robot,{...fast,progress:p=>{stop=p>.6;},cancelled:()=>stop}),null);
});
test('the artist take can be traced, vocoded and exported on its original timeline',async()=>{
  const settings={...robot,tune:true,anchor:2};
  const vocal=await renderVocal(demoChannels,48000,settings,fast);
  const score=melody(vocal.readings,DEMO.seconds);
  assert.ok(score.length>10);
  const played=await renderVocal(demoChannels,48000,settings,{...fast,score});
  for(const r of [vocal,played]){
    assert.ok(r.peak>.02 && r.peak<=1, `Vocoder peak ${r.peak}`);
    assert.equal(encodeWav(r.channels,48000).byteLength,demoBytes.length);
  }
});
for (let preset = 0; preset < PRESETS.length; preset++) test(`real vocal renders safely with ${PRESETS[preset].name}`, async () => {
  const result = await renderVocal(demoChannels, 48000, applyPreset(DEFAULTS, preset), fast);
  assert.equal(result.channels.length, 2); assert.equal(result.channels[0].length, 1452521);
  assert.ok(result.peak > .02 && result.peak <= 1, `Unexpected peak: ${result.peak}`);
  for (const channel of result.channels) assert.ok(channel.every(Number.isFinite));
  const voiced = result.readings.filter(reading => reading.frequency > 0);
  assert.ok(voiced.length > 150 && voiced.length < result.readings.length);
  assert.equal(result.readings.at(-1).frequency, 0, 'Trailing silence must not retain a stale note');
});

for (const anchor of [1, 2]) test(`the real stem renders safely with note anchoring mode ${anchor}`, async () => {
  const result = await renderVocal(demoChannels, 48000, { ...applyPreset(DEFAULTS, 3), anchor }, fast);
  assert.equal(result.channels[0].length, 1452521);
  assert.ok(result.peak > .02 && result.peak <= 1, `Unexpected peak: ${result.peak}`);
  for (const channel of result.channels) assert.ok(channel.every(Number.isFinite));
  assert.equal(result.readings.at(-1).target, -1);
});
