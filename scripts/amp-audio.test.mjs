import test from 'node:test';
import assert from 'node:assert/strict';
import { AmpAudio, mixGains, nextBarTime, nextLoopBarTime, synthesizeDemo } from '../dist/amps/playground/audio.js';
import { normalizeDynamics } from '../dist/amps/playground/dynamics.js';

test('downbeat scheduling leaves enough lead time and uses the transport origin', () => {
  const bpm = 120;
  assert.equal(nextBarTime(4.1, 0, bpm), 6);
  assert.equal(nextBarTime(5.99, 0, bpm), 8);
  assert.equal(nextBarTime(0.2, -1, bpm), 1);
  assert.equal(nextBarTime(5, 0, null), 5);
  for (let index = 0; index < 500; index++) {
    const now = index / 13;
    const origin = -0.773;
    const time = nextBarTime(now, origin, 92);
    assert.ok(time >= now + 0.065 - 1e-9);
    const bar = (time - origin) / (4 * 60 / 92);
    assert.ok(Math.abs(bar - Math.round(bar)) < 1e-9);
  }
});

test('A/B weights preserve headroom for correlated sources throughout the slider', () => {
  for (let index = -10; index <= 110; index++) {
    const [a, b] = mixGains(index / 100);
    assert.ok(a >= 0 && b >= 0 && a <= 1 && b <= 1);
    assert.equal(a + b, 1);
  }
  assert.deepEqual(mixGains(Number.NaN), [1, 0]);
});

test('bar cues agree with the displayed loop downbeat when local audio has a partial final bar', () => {
  // A five-second file at 120 BPM repeats after two and a half bars.
  assert.equal(nextLoopBarTime(4.1, 0, 120, 5), 5);
  assert.equal(nextLoopBarTime(5.2, 0, 120, 5), 7);
  assert.equal(nextLoopBarTime(9.96, 0, 120, 5), 12);
  assert.equal(nextLoopBarTime(9.9, 0, 120, 5), 10);
  assert.equal(nextLoopBarTime(4.95, 0, 120, 5), 7);
});

test('synthesized demo is finite, musical-length stereo with bounded peaks and a continuous seam', () => {
  const sampleRate = 22050;
  const demo = synthesizeDemo(sampleRate);
  assert.ok(Math.abs(demo.duration - 16 * 60 / 92) < 1 / sampleRate);
  assert.equal(demo.channels.length, 2);
  let stereoDifference = 0;
  for (const channel of demo.channels) {
    let peak = 0;
    let energy = 0;
    for (const sample of channel) {
      assert.ok(Number.isFinite(sample));
      peak = Math.max(peak, Math.abs(sample));
      energy += sample * sample;
    }
    assert.ok(peak <= 0.560001 && peak > 0.45);
    assert.ok(Math.sqrt(energy / channel.length) > 0.015);
    assert.ok(Math.abs(channel.at(-1) - channel[0]) < 0.025, 'loop boundary should not contain an abrupt click');
  }
  for (let index = 0; index < demo.channels[0].length; index++) stereoDifference += Math.abs(demo.channels[0][index] - demo.channels[1][index]);
  assert.ok(stereoDifference > 10);
  const again = synthesizeDemo(sampleRate);
  assert.deepEqual(again.channels[0], demo.channels[0], 'demo must be reproducible across visits');
});

test('unknown-tempo and paused requests apply immediately without starting an audio context', () => {
  const amp = new AmpAudio();
  amp.setTempo(null);
  assert.equal(amp.queueMorph(1), null);
  assert.equal(amp.getState().morph, 1);
  assert.equal(amp.context, null);
  assert.equal(amp.getState().playing, false);
  assert.equal(amp.getState().queued, null);
  amp.setPair('fuzz', 'clean');
  assert.equal(amp.getState().presetA, 'fuzz');
  assert.throws(() => amp.setPair('invented', 'clean'));
  assert.throws(() => amp.setTempo(0));
  assert.throws(() => amp.setTempo(500));
  amp.useDemo();
  assert.equal(amp.getState().bpm, 92);
  assert.equal(amp.getState().source.kind, 'demo');
  assert.equal(amp.getState().source.spotifyUrl, null);
  assert.equal(amp.getWaveform().length, 160);
  amp.dispose();
});

test('oversized uploads are rejected before reading the file or creating a context', async () => {
  const amp = new AmpAudio();
  let read = false;
  await assert.rejects(amp.loadFile({ size: 31 * 1024 * 1024, arrayBuffer: async () => { read = true; return new ArrayBuffer(0); } }), /30 MB/);
  assert.equal(read, false);
  assert.equal(amp.context, null);
  amp.dispose();
});

// Small AudioContext contract fixture: it records scheduled automation and source
// starts, allowing lifecycle races to be checked without pretending to render DSP.
class Parameter {
  constructor() { this.value = 0; this.events = []; }
  setValueAtTime(value, time) { this.value = value; this.events.push({ kind: 'value', value, time }); }
  linearRampToValueAtTime(value, time) { this.events.push({ kind: 'ramp', value, time }); }
  setTargetAtTime(value, time, constant) { this.events.push({ kind: 'target', value, time, constant }); }
  cancelAndHoldAtTime(time) { this.events = this.events.filter(event => event.time < time); }
  cancelScheduledValues(time) { this.events = this.events.filter(event => event.time < time); }
}

class AudioNodeFixture {
  constructor() {
    for (const property of ['gain', 'frequency', 'Q', 'delayTime', 'threshold', 'knee', 'ratio', 'attack', 'release']) this[property] = new Parameter();
    this.connections = [];
  }
  connect(node) { this.connections.push(node); return node; }
  disconnect() { this.connections = []; }
  getFloatTimeDomainData(data) { data.fill(0); }
}

class AudioContextFixture {
  constructor() {
    this.state = 'suspended'; this.currentTime = 0; this.sampleRate = 8000;
    this.destination = new AudioNodeFixture(); this.sources = []; this.parameters = [];
    this.audioWorklet = { addModule: async () => {} };
  }
  createGain() { const node = new AudioNodeFixture(); this.parameters.push(node.gain); return node; }
  createDynamicsCompressor() { const node = new AudioNodeFixture(); this.parameters.push(node.threshold, node.ratio, node.attack, node.release); return node; }
  createWaveShaper() { return new AudioNodeFixture(); }
  createAnalyser() { return new AudioNodeFixture(); }
  createBiquadFilter() { const node = new AudioNodeFixture(); this.parameters.push(node.frequency, node.Q); return node; }
  createDelay() { const node = new AudioNodeFixture(); this.parameters.push(node.delayTime); return node; }
  createConvolver() { return new AudioNodeFixture(); }
  createBuffer(numberOfChannels, length, sampleRate) {
    const channels = Array.from({ length: numberOfChannels }, () => new Float32Array(length));
    return { numberOfChannels, length, sampleRate, duration: length / sampleRate, getChannelData: index => channels[index], copyToChannel: (data, index) => channels[index].set(data) };
  }
  createBufferSource() {
    const source = new AudioNodeFixture();
    source.starts = []; source.stops = [];
    source.start = (...args) => source.starts.push(args);
    source.stop = (...args) => source.stops.push(args);
    this.sources.push(source);
    return source;
  }
  resume() { return new Promise(resolve => { this.finishResume = () => { this.state = 'running'; resolve(); }; }); }
  decodeAudioData() { return new Promise(resolve => { this.finishDecode = resolve; }); }
  close() { this.state = 'closed'; return Promise.resolve(); }
}

class WorkletFixture extends AudioNodeFixture {
  constructor(context, name, options) {
    super();
    this.parameters = new Map();
    for (const [key, value] of Object.entries(options.parameterData)) {
      const parameter = new Parameter(); parameter.value = value;
      this.parameters.set(key, parameter); context.parameters.push(parameter);
    }
  }
}
globalThis.AudioWorkletNode = WorkletFixture;

test('a hidden-page pause prevents an in-flight audio unlock from starting later', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    const firstPlay = amp.play();
    amp.pause();
    amp.context.finishResume();
    assert.equal(await firstPlay, false);
    assert.equal(amp.context.sources.length, 0, 'canceled unlock must not create a source');
    assert.equal(amp.getState().playing, false);
    await amp.play();
    amp.context.currentTime = 1.25;
    amp.pause();
    assert.equal(amp.getState().currentTime, 1.25);
    assert.equal(amp.context.sources[0].stops.length, 1);
    await amp.play();
    assert.equal(amp.context.sources.length, 2, 'resume needs a fresh one-shot source');
    assert.equal(amp.context.sources[1].starts[0][1], 1.25, 'resume must keep loop position');
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('queued changes are scheduled ahead, replaceable, and canceled by pause', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    const playing = amp.play(); amp.context.finishResume(); await playing;
    amp.context.currentTime = 0.3;
    const first = amp.queueMorph(1);
    assert.ok(amp.context.parameters.some(parameter => parameter.events.some(event => event.time === first.at && event.value === 1)), 'cue must already exist in the audio automation before UI polling');
    assert.equal(amp.getState().morph, 0.25);
    amp.context.currentTime = 0.6;
    const replacement = amp.queueMorph(0.5);
    const pending = amp.context.parameters.flatMap(parameter => parameter.events).filter(event => event.time > amp.context.currentTime);
    assert.equal(pending.length, 2, 'only the two replacement blend gains should remain queued');
    assert.ok(pending.every(event => event.time === replacement.at && event.value === 0.5));
    amp.context.currentTime = replacement.at + 0.1;
    assert.equal(amp.getState().morph, 0.5);
    assert.equal(amp.getState().queued, null);
    amp.queueMorph(0);
    amp.pause();
    assert.equal(amp.getState().queued, null);
    const futureTargets = amp.context.parameters.flatMap(parameter => parameter.events).filter(event => event.kind === 'target' && event.time > amp.context.currentTime);
    assert.equal(futureTargets.length, 0, 'pause must remove the pending tone automation');
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('a late file decode cannot replace a newly selected demo or revive a disposed session', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    const file = { name: 'unpublished.wav', size: 2000, arrayBuffer: async () => new ArrayBuffer(10) };
    const loading = amp.loadFile(file);
    await Promise.resolve();
    const decoded = amp.context.createBuffer(1, 8000, 8000);
    amp.useDemo();
    amp.context.finishDecode(decoded);
    assert.equal(await loading, false);
    assert.equal(amp.getState().source.kind, 'demo');
    assert.equal(amp.getState().playing, false);
    const second = amp.loadFile(file);
    await Promise.resolve();
    amp.dispose();
    amp.context.finishDecode(decoded);
    assert.equal(await second, false);
    assert.equal(amp.context.sources.length, 0);
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('full tones apply while stopped without creating audio, with validated five-slot metadata', () => {
  const amp = new AmpAudio();
  const tone = { id: 'room-fuzz', name: 'Room fuzz', slot: 5, presetA: 'warm', presetB: 'fuzz', morph: 0.7 };
  amp.setBypass(true);
  assert.equal(amp.queueTone(tone), null);
  assert.equal(amp.context, null);
  assert.equal(amp.getState().presetB, 'fuzz');
  assert.equal(amp.getState().morph, 0.7);
  assert.equal(amp.getState().bypass, false);
  assert.deepEqual(amp.getState().tone, { ...tone, dynamics: normalizeDynamics() });
  assert.throws(() => amp.queueTone({ ...tone, slot: 6 }), /1 through 5/);
  assert.throws(() => amp.queueTone({ ...tone, presetA: 'invented' }), /valid effect presets/);
  assert.throws(() => amp.queueTone({ ...tone, morph: NaN }), /valid A\/B blend/);
  amp.setMorph(0.3);
  assert.equal(amp.getState().tone, null, 'manual changes become a custom sound');
  amp.dispose();
});

test('a full-tone cue schedules both effect chains and bypass exit before any UI callback', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    amp.setBypass(true);
    const playing = amp.play(); amp.context.finishResume(); await playing;
    amp.context.currentTime = 0.4;
    const tone = { id: 'cosmic-fuzz', name: 'Cosmic fuzz', slot: 4, presetA: 'fuzz', presetB: 'space', morph: 0.82 };
    const pending = amp.queueTone(tone);
    assert.equal(pending.kind, 'tone');
    assert.deepEqual(pending.tone, { ...tone, dynamics: normalizeDynamics() });
    assert.equal(amp.getState().presetA, 'warm', 'current pair must not change ahead of the downbeat');
    assert.equal(amp.getState().bypass, true, 'a queued gesture must leave fist bypass active until the downbeat');
    assert.equal(amp.getState().tone, null);
    const atEvents = amp.context.parameters.flatMap(parameter => parameter.events).filter(event => event.time === pending.at);
    assert.ok(atEvents.length >= 24, 'both complete chains, blends, and wet/dry outputs need audio-clock events');
    assert.ok(amp._chainA.tone.frequency.events.some(event => event.time === pending.at && event.value === 2700));
    assert.ok(amp._chainB.tone.frequency.events.some(event => event.time === pending.at && event.value === 6700));
    assert.ok(amp._wetGain.gain.events.some(event => event.kind === 'ramp' && event.time === pending.at + 0.012 && event.value === 1));
    amp.context.currentTime = pending.at + 0.1;
    const state = amp.getState();
    assert.equal(state.queued, null);
    assert.equal(state.presetA, 'fuzz');
    assert.equal(state.morph, 0.82);
    assert.equal(state.bypass, false);
    assert.deepEqual(state.tone, { ...tone, dynamics: normalizeDynamics() });
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('replacing a tone then making a fist cancels every future change and cannot leave bypass later', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    const playing = amp.play(); amp.context.finishResume(); await playing;
    amp.context.currentTime = 0.3;
    const first = amp.queueTone({ id: 'fuzz', name: 'Fuzz', slot: 2, presetA: 'fuzz', presetB: 'space', morph: 0.9 });
    amp.context.currentTime = 0.6;
    amp.queueTone({ id: 'glass', name: 'Glass room', slot: 1, presetA: 'clean', presetB: 'warm', morph: 0.15 });
    const futureFilterA = amp._chainA.tone.frequency.events.filter(event => event.time > amp.context.currentTime);
    assert.equal(futureFilterA.length, 1);
    assert.equal(futureFilterA[0].value, 8800, 'replaced tone frequency must not remain queued');
    amp.context.currentTime = 0.9;
    const position = amp.getState().currentTime;
    amp.setBypass(true);
    assert.equal(amp.getState().queued, null);
    assert.equal(amp.getState().bypass, true);
    assert.equal(amp.getState().currentTime, position, 'fist must not move or stop the loop');
    assert.equal(amp.getState().playing, true);
    const futureEvents = amp.context.parameters.flatMap(parameter => parameter.events).filter(event => event.time > amp.context.currentTime + 0.02);
    assert.equal(futureEvents.length, 0, 'all delayed chain and bypass events must be canceled');
    assert.equal(amp._wetGain.gain.events.at(-1).value, 0, 'wet output reaches exactly zero after the anti-click ramp');
    assert.equal(amp._dryGain.gain.events.at(-1).value, 1);
    amp.context.currentTime = first.at + 1;
    assert.equal(amp.getState().bypass, true, 'a canceled slot must never turn effects back on later');
    assert.equal(amp.getState().presetA, 'warm');
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('adjustable dynamics merge controls, remain isolated in state, and migrate old tones', () => {
  const amp = new AmpAudio();
  amp.setDynamics({ compressor: { threshold: -38, ratio: 7 }, gate: { hold: 0.2 } });
  amp.setDynamics({ compressor: { makeup: 4 } });
  let state = amp.getState();
  assert.equal(state.dynamics.compressor.threshold, -38);
  assert.equal(state.dynamics.compressor.ratio, 7);
  assert.equal(state.dynamics.compressor.makeup, 4);
  assert.equal(state.dynamics.gate.hold, 0.2);
  state.dynamics.gate.enabled = false;
  assert.equal(amp.getState().dynamics.gate.enabled, true);
  amp.queueTone({ id: 'old-tone', name: 'Legacy tone', slot: 1, presetA: 'warm', presetB: 'space', morph: 0.5 });
  assert.deepEqual(amp.getState().dynamics, normalizeDynamics(), 'legacy tones get complete deterministic defaults');
  amp.setDynamics({ gate: { enabled: false } });
  assert.equal(amp.getState().tone, null);
  amp.dispose();
});

test('tone cues automate compressor and gate settings, and a fist cancels their future events', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    const playing = amp.play(); amp.context.finishResume(); await playing;
    amp.context.currentTime = 0.3;
    const dynamics = normalizeDynamics({ compressor: { threshold: -40, ratio: 12, makeup: 6 }, gate: { threshold: -25, hold: 0.25 } });
    const tone = { id: 'tight', name: 'Tight', slot: 5, presetA: 'fuzz', presetB: 'clean', morph: 0.3, dynamics };
    const queued = amp.queueTone(tone);
    assert.equal(amp.getState().dynamics.compressor.threshold, -24);
    assert.ok(amp._compressor.threshold.events.some(event => event.time === queued.at && event.value === -40));
    assert.ok(amp._compressor.ratio.events.some(event => event.time === queued.at && event.value === 12));
    assert.ok(amp._compressorMakeup.gain.events.some(event => event.time === queued.at && Math.abs(event.value - 10 ** 0.3) < 1e-9));
    assert.ok(amp._gate.parameters.get('threshold').events.some(event => event.time === queued.at && event.value === -25));
    amp.context.currentTime = 0.6;
    amp.setBypass(true);
    assert.equal(amp.context.parameters.flatMap(parameter => parameter.events).filter(event => event.time > amp.context.currentTime + 0.02).length, 0);
    assert.equal(amp.getState().dynamics.compressor.threshold, -24);
    const again = amp.queueTone(tone);
    assert.equal(amp.getState().bypass, true);
    amp.context.currentTime = again.at + 0.1;
    assert.deepEqual(amp.getState().dynamics, dynamics);
    assert.equal(amp.getState().bypass, false);
    assert.deepEqual(amp.getState().tone.dynamics, dynamics);
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('a pause while the worklet loads prevents delayed playback', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    amp._ensureContext();
    let finishModule;
    amp.context.audioWorklet.addModule = () => new Promise(resolve => { finishModule = resolve; });
    const playing = amp.play();
    amp.context.finishResume();
    amp.pause();
    finishModule();
    assert.equal(await playing, false);
    assert.equal(amp.context.sources.length, 0);
    assert.equal(amp.getState().playing, false);
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('unsupported worklets report a gate startup error instead of silently playing ungated audio', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    amp._ensureContext(); amp.context.audioWorklet = null;
    const playing = amp.play(); amp.context.finishResume();
    await assert.rejects(playing, /cannot run the noise gate/);
    assert.equal(amp.context.sources.length, 0);
    assert.match(amp.getState().dynamicsError, /noise gate/);
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});
