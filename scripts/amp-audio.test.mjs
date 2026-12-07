import test from 'node:test';
import assert from 'node:assert/strict';
import { AmpAudio, mixGains, nextBarTime, nextLoopBarTime, synthesizeDemo } from '../dist/amps/playground/audio.js';
import { normalizeDynamics } from '../dist/amps/playground/dynamics.js';
import { effectDefaults, normalizeEffects, normalizeOrder, DEFAULT_ORDER } from '../dist/amps/playground/effects.js';

const completeTone = tone => ({ ...tone, mode: tone.mode === 'single' ? 'single' : 'blend', dynamics: normalizeDynamics(tone.dynamics), effects: normalizeEffects(tone.effects, tone.presetA, tone.presetB), order: normalizeOrder(tone.order) });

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
  amp.setQuantize(true);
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
    this.connectionDetails = [];
  }
  connect(node, output = 0, input = 0) { this.connections.push(node); this.connectionDetails.push({ node, output, input }); return node; }
  disconnect(node) { this.connections = node ? this.connections.filter(connection => connection !== node) : []; this.connectionDetails = node ? this.connectionDetails.filter(connection => connection.node !== node) : []; }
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
  createDelay(maxDelayTime) { const node = new AudioNodeFixture(); node.maxDelayTime = maxDelayTime; this.parameters.push(node.delayTime); return node; }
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
    this.numberOfInputs = options.numberOfInputs;
    this.port = { messages: [], closed: false, postMessage: message => this.port.messages.push(message), close: () => { this.port.closed = true; } };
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
    amp.setQuantize(true);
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
  amp.setQuantize(true);
  const tone = { id: 'room-fuzz', name: 'Room fuzz', slot: 5, presetA: 'warm', presetB: 'fuzz', morph: 0.7 };
  amp.setBypass(true);
  assert.equal(amp.queueTone(tone), null);
  assert.equal(amp.context, null);
  assert.equal(amp.getState().presetB, 'fuzz');
  assert.equal(amp.getState().morph, 0.7);
  assert.equal(amp.getState().bypass, false);
  assert.deepEqual(amp.getState().tone, completeTone(tone));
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
    amp.setQuantize(true);
    amp.setBypass(true);
    const playing = amp.play(); amp.context.finishResume(); await playing;
    amp.context.currentTime = 0.4;
    const tone = { id: 'cosmic-fuzz', name: 'Cosmic fuzz', slot: 4, presetA: 'fuzz', presetB: 'space', morph: 0.82 };
    const pending = amp.queueTone(tone);
    assert.equal(pending.kind, 'tone');
    assert.deepEqual(pending.tone, completeTone(tone));
    assert.equal(amp.getState().presetA, 'warm', 'current pair must not change ahead of the downbeat');
    assert.equal(amp.getState().bypass, true, 'a queued gesture must leave fist bypass active until the downbeat');
    assert.equal(amp.getState().tone, null);
    const incoming = amp._queuedBank;
    assert.equal(incoming.a.tone.frequency.value, 2700);
    assert.equal(incoming.b.tone.frequency.value, 6700);
    assert.equal(amp._chainA.tone.frequency.value, 3900, 'the current graph retains its sound until the cue');
    assert.ok(incoming.input.gain.events.some(event => event.time === pending.at && event.value === 1));
    assert.ok(incoming.output.gain.events.some(event => event.kind === 'ramp' && event.time === pending.at + 0.012 && event.value === 1));
    assert.ok(amp._bank.output.gain.events.some(event => event.kind === 'ramp' && event.time === pending.at + 0.012 && event.value === 0));
    assert.ok(amp._wetGain.gain.events.some(event => event.kind === 'ramp' && event.time === pending.at + 0.012 && event.value === 1));
    amp.context.currentTime = pending.at + 0.1;
    const state = amp.getState();
    assert.equal(state.queued, null);
    assert.equal(state.presetA, 'fuzz');
    assert.equal(state.morph, 0.82);
    assert.equal(state.bypass, false);
    assert.deepEqual(state.tone, completeTone(tone));
    assert.equal(amp._bank, incoming);
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('replacing a tone then making a fist cancels every future change and cannot leave bypass later', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    amp.setQuantize(true);
    const playing = amp.play(); amp.context.finishResume(); await playing;
    amp.context.currentTime = 0.3;
    const first = amp.queueTone({ id: 'fuzz', name: 'Fuzz', slot: 2, presetA: 'fuzz', presetB: 'space', morph: 0.9 });
    const discarded = amp._queuedBank;
    amp.context.currentTime = 0.6;
    amp.queueTone({ id: 'glass', name: 'Glass room', slot: 1, presetA: 'clean', presetB: 'warm', morph: 0.15 });
    assert.equal(discarded.disposed, true, 'the replaced tone graph must be disconnected');
    assert.equal(amp._queuedBank.a.tone.frequency.value, 8800);
    assert.equal(amp._chainA.tone.frequency.value, 3900);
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
    amp.setQuantize(true);
    const playing = amp.play(); amp.context.finishResume(); await playing;
    amp.context.currentTime = 0.3;
    const dynamics = normalizeDynamics({ compressor: { threshold: -40, ratio: 12, makeup: 6 }, gate: { threshold: -25, hold: 0.25 } });
    const tone = { id: 'tight', name: 'Tight', slot: 5, presetA: 'fuzz', presetB: 'clean', morph: 0.3, dynamics };
    const queued = amp.queueTone(tone);
    assert.equal(amp.getState().dynamics.compressor.threshold, -24);
    for (const chain of [amp._queuedBank.a, amp._queuedBank.b]) {
      assert.equal(chain.compressor.threshold.value, -40);
      assert.equal(chain.compressor.ratio.value, 12);
      assert.ok(Math.abs(chain.compressorMakeup.gain.value - 10 ** 0.3) < 1e-9);
      assert.equal(chain.gate.parameters.get('threshold').value, -25);
    }
    assert.equal(amp._compressor.threshold.value, -24);
    assert.ok(amp._queuedBank.output.gain.events.some(event => event.time === queued.at + 0.012 && event.value === 1));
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

const RECORDING = Object.freeze({ id: 'weird-pretty-riff', kind: 'recording', title: 'Weird & Pretty', artist: 'Jesse from the Future', url: './audio/weird-pretty-riff.wav', bpm: null, bars: null, duration: 20, waveform: Array(160).fill(0.12), spotifyUrl: 'https://open.spotify.com/track/66VwW48NhOrtKDOPIcr5PQ' });
const turn = () => new Promise(resolve => setImmediate(resolve));
const audioResponse = () => ({ ok: true, status: 200, headers: { get: () => '20' }, arrayBuffer: async () => new ArrayBuffer(20) });

test('recording selection is lazy, keeps honest metadata, and rejects off-site URLs', () => {
  const originalFetch = globalThis.fetch;
  let requests = 0; globalThis.fetch = () => { requests++; throw new Error('must not fetch'); };
  const amp = new AmpAudio();
  try {
    amp.useRecording(RECORDING);
    const state = amp.getState();
    assert.equal(requests, 0);
    assert.equal(amp.context, null);
    assert.equal(state.playing, false);
    assert.equal(state.loadingSource, false);
    assert.equal(state.duration, 20);
    assert.equal(state.bpm, null);
    assert.equal(state.source.bars, null);
    assert.equal(state.source.kind, 'recording');
    assert.equal(state.source.title, 'Weird & Pretty');
    assert.equal(state.source.artist, 'Jesse from the Future');
    assert.equal(state.source.spotifyUrl, RECORDING.spotifyUrl);
    assert.equal(amp.getWaveform().length, 160);
    assert.throws(() => amp.useRecording({ ...RECORDING, url: 'https://unrelated.example/riff.wav' }), /this site/);
    amp.useDemo();
    assert.equal(amp.getState().source.kind, 'demo');
    assert.equal(amp.getState().source.spotifyUrl, null);
  } finally { amp.dispose(); globalThis.fetch = originalFetch; }
});

test('Play unlocks first, lazily fetches and decodes the recording, then reuses its buffer', async () => {
  const originalContext = globalThis.AudioContext, originalFetch = globalThis.fetch;
  globalThis.AudioContext = AudioContextFixture;
  let requests = 0, requestOptions, requestUrl;
  globalThis.fetch = async (url, options) => { requests++; requestOptions = options; requestUrl = url; return audioResponse(); };
  const amp = new AmpAudio();
  try {
    amp.useRecording(RECORDING);
    const playing = amp.play();
    assert.equal(typeof amp.context.finishResume, 'function', 'unlock must already be requested inside Play');
    assert.equal(amp.getState().loadingSource, true);
    assert.equal(amp.context.sources.length, 0);
    amp.context.finishResume();
    await turn();
    amp.context.finishDecode(amp.context.createBuffer(2, 160000, 8000));
    assert.equal(await playing, true);
    assert.equal(amp.getState().loadingSource, false);
    assert.equal(amp.getState().source.kind, 'recording');
    assert.equal(amp.getState().source.spotifyUrl, RECORDING.spotifyUrl);
    assert.equal(amp.getState().duration, 20);
    assert.equal(requestOptions.mode, 'same-origin');
    assert.match(requestUrl, /\/playground\/audio\/weird-pretty-riff\.wav$/);
    amp.pause(); await amp.play();
    assert.equal(requests, 1, 'pause/resume must not download again');
    amp.useDemo(); amp.useRecording(RECORDING); await amp.play();
    assert.equal(requests, 1, 'returning to this recording can reuse its decoded buffer');
  } finally { amp.dispose(); globalThis.AudioContext = originalContext; globalThis.fetch = originalFetch; }
});

test('source changes abort recorded fetching and ignore late decoding without autoplay', async () => {
  const originalContext = globalThis.AudioContext, originalFetch = globalThis.fetch;
  globalThis.AudioContext = AudioContextFixture;
  let resolveFetch, signal;
  globalThis.fetch = (url, options) => { signal = options.signal; return new Promise(resolve => { resolveFetch = resolve; }); };
  const amp = new AmpAudio();
  try {
    amp.useRecording(RECORDING);
    const pending = amp.play(); amp.context.finishResume(); await turn();
    amp.useDemo();
    assert.equal(signal.aborted, true);
    resolveFetch(audioResponse());
    assert.equal(await pending, false);
    assert.equal(amp.getState().source.kind, 'demo');
    assert.equal(amp.getState().source.spotifyUrl, null);
    assert.equal(amp.context.sources.length, 0);
    globalThis.fetch = async () => audioResponse();
    amp.useRecording(RECORDING);
    const decoding = amp.play(); await turn();
    const finishDecode = amp.context.finishDecode;
    amp.useDemo();
    finishDecode(amp.context.createBuffer(2, 160000, 8000));
    assert.equal(await decoding, false);
    assert.equal(amp.getState().source.kind, 'demo');
    assert.equal(amp.getState().loadingSource, false);
    assert.equal(amp.context.sources.length, 0);
  } finally { amp.dispose(); globalThis.AudioContext = originalContext; globalThis.fetch = originalFetch; }
});

test('pausing during a recording load prevents late playback while retaining the useful decoded buffer', async () => {
  const originalContext = globalThis.AudioContext, originalFetch = globalThis.fetch;
  globalThis.AudioContext = AudioContextFixture;
  let requests = 0; globalThis.fetch = async () => { requests++; return audioResponse(); };
  const amp = new AmpAudio();
  try {
    amp.useRecording(RECORDING);
    const playing = amp.play(); amp.context.finishResume(); await turn();
    amp.pause();
    amp.context.finishDecode(amp.context.createBuffer(2, 160000, 8000));
    assert.equal(await playing, false);
    assert.equal(amp.context.sources.length, 0);
    assert.equal(amp.getState().source.kind, 'recording');
    assert.equal(amp.getState().loadingSource, false);
    assert.equal(await amp.play(), true);
    assert.equal(requests, 1);
  } finally { amp.dispose(); globalThis.AudioContext = originalContext; globalThis.fetch = originalFetch; }
});

test('recording failures are clear and retryable; local imports discard recording links', async () => {
  const originalContext = globalThis.AudioContext, originalFetch = globalThis.fetch;
  globalThis.AudioContext = AudioContextFixture;
  globalThis.fetch = () => { throw new Error('connection failed'); };
  const amp = new AmpAudio();
  try {
    amp.useRecording(RECORDING);
    const failed = amp.play(); amp.context.finishResume();
    await assert.rejects(failed, /Weird & Pretty could not load.*retry/);
    assert.equal(amp.getState().loadingSource, false);
    assert.match(amp.getState().sourceError, /connection failed/);
    assert.equal(amp.getState().source.kind, 'recording');
    globalThis.fetch = async () => audioResponse();
    const retry = amp.play(); await turn();
    amp.context.finishDecode(amp.context.createBuffer(2, 160000, 8000));
    assert.equal(await retry, true);
    assert.equal(amp.getState().sourceError, null);
    const imported = amp.loadFile({ name: 'private-riff.wav', size: 20, arrayBuffer: async () => new ArrayBuffer(20) });
    await turn();
    amp.context.finishDecode(amp.context.createBuffer(1, 8000, 8000));
    assert.equal(await imported, true);
    assert.equal(amp.getState().source.kind, 'local');
    assert.equal(amp.getState().source.title, 'private-riff.wav');
    assert.equal(amp.getState().source.spotifyUrl, null);
    assert.equal(amp.getState().playing, false);
  } finally { amp.dispose(); globalThis.AudioContext = originalContext; globalThis.fetch = originalFetch; }
});

test('disposing during a recording fetch aborts it and prevents source resurrection', async () => {
  const originalContext = globalThis.AudioContext, originalFetch = globalThis.fetch;
  globalThis.AudioContext = AudioContextFixture;
  let finish, signal;
  globalThis.fetch = (url, options) => { signal = options.signal; return new Promise(resolve => { finish = resolve; }); };
  const amp = new AmpAudio();
  try {
    amp.useRecording(RECORDING);
    const playing = amp.play(); amp.context.finishResume(); await turn();
    amp.dispose();
    assert.equal(signal.aborted, true);
    finish(audioResponse());
    assert.equal(await playing, false);
    assert.equal(amp.context.sources.length, 0);
    assert.equal(amp.getState().loadingSource, false);
  } finally { amp.dispose(); globalThis.AudioContext = originalContext; globalThis.fetch = originalFetch; }
});

const PICKUP = Object.freeze({ ...RECORDING, bpm: 107, tempoApproximate: true, beatAnchor: { time: 39211 / 48000, beat: 2.5 } });

test('pickup metadata is validated and cloned; manual tempo retains the anchor but clears approximate status', () => {
  const amp = new AmpAudio();
  try {
    amp.useRecording(PICKUP);
    let state = amp.getState();
    assert.equal(state.source.tempoApproximate, true);
    assert.deepEqual(state.source.beatAnchor, PICKUP.beatAnchor);
    assert.equal(state.beat, 2, 'the preserved file lead-in begins during beat two, not on a fabricated downbeat');
    state.source.beatAnchor.time = 0;
    assert.equal(amp.getState().source.beatAnchor.time, 39211 / 48000);
    assert.throws(() => amp.useRecording({ ...PICKUP, beatAnchor: { time: -1, beat: 2.5 } }), /valid beat anchor/);
    assert.throws(() => amp.useRecording({ ...PICKUP, beatAnchor: { time: 0.8, beat: 4 } }), /valid beat anchor/);
    amp.setTempo(106);
    state = amp.getState();
    assert.equal(state.source.tempoApproximate, false);
    assert.deepEqual(state.source.beatAnchor, PICKUP.beatAnchor);
    amp.useDemo();
    assert.deepEqual(amp.getState().source.beatAnchor, { time: 0, beat: 0 });
  } finally { amp.dispose(); }
});

test('anchored downbeats follow the pickup through the file seam and never invent a seam downbeat', () => {
  const offset = PICKUP.beatAnchor.time - PICKUP.beatAnchor.beat * 60 / PICKUP.bpm;
  const first = PICKUP.beatAnchor.time + (4 - PICKUP.beatAnchor.beat) * 60 / PICKUP.bpm;
  assert.ok(Math.abs(offset - -0.5849733255451714) < 1e-9);
  assert.ok(Math.abs(first - 1.6580173286604363) < 1e-9);
  assert.ok(Math.abs(nextLoopBarTime(0.9, 0, 107, 20, 4, 0.065, offset) - first) < 1e-9);
  assert.ok(Math.abs(nextLoopBarTime(19.8, 0, 107, 20, 4, 0.065, offset) - (20 + first)) < 1e-9);
  assert.ok(Math.abs(nextLoopBarTime(20.1, 0, 107, 20, 4, 0.065, offset) - (20 + first)) < 1e-9);
  assert.equal(nextLoopBarTime(0.2, 0, 107, 1, 4, 0.065, offset), 0.2, 'a short loop with no valid downbeat requests immediate application');
});

test('the first recorded note is on 3&, and queued tone activation matches beat one before and after wrapping', async () => {
  const originalContext = globalThis.AudioContext, originalFetch = globalThis.fetch;
  globalThis.AudioContext = AudioContextFixture; globalThis.fetch = async () => audioResponse();
  const amp = new AmpAudio();
  try {
    amp.setQuantize(true);
    amp.useRecording(PICKUP);
    const playing = amp.play(); amp.context.finishResume(); await turn();
    amp.context.finishDecode(amp.context.createBuffer(2, 160000, 8000)); await playing;
    amp.context.currentTime = PICKUP.beatAnchor.time;
    assert.ok(Math.abs(amp.getState().beatPosition - 2.5) < 1e-9);
    assert.equal(amp.getState().beat, 3);
    amp.context.currentTime = 0.9;
    const tone = amp.queueTone({ id: 'pickup-test', name: 'Pickup test', slot: 3, presetA: 'clean', presetB: 'space', morph: 0.8 });
    assert.ok(Math.abs(tone.at - 1.6580173286604363) < 1 / 48000);
    amp.context.currentTime = tone.at;
    assert.equal(amp.getState().beat, 1);
    assert.equal(amp.getState().tone.id, 'pickup-test');
    amp.context.currentTime = 19.8;
    const wrapped = amp.queueMorph(0.2);
    assert.ok(Math.abs(wrapped.at - 21.6580173286604363) < 1 / 48000);
    amp.context.currentTime = 20.001;
    assert.equal(amp.getState().beat, 2, 'file wrap preserves the pickup phase, not beat one');
    assert.equal(amp.getState().morph, 0.8);
    amp.context.currentTime = wrapped.at;
    assert.equal(amp.getState().beat, 1);
    assert.equal(amp.getState().morph, 0.2);
    assert.equal(amp.getState().duration, 20, 'the supplied sample must remain untrimmed');
  } finally { amp.dispose(); globalThis.AudioContext = originalContext; globalThis.fetch = originalFetch; }
});

test('a very short anchored loop with no downbeat applies tones immediately instead of queuing forever', async () => {
  const originalContext = globalThis.AudioContext, originalFetch = globalThis.fetch;
  globalThis.AudioContext = AudioContextFixture; globalThis.fetch = async () => audioResponse();
  const amp = new AmpAudio();
  try {
    amp.setQuantize(true);
    amp.useRecording({ ...PICKUP, duration: 1 });
    const playing = amp.play(); amp.context.finishResume(); await turn();
    amp.context.finishDecode(amp.context.createBuffer(2, 8000, 8000)); await playing;
    amp.context.currentTime = 0.2;
    assert.equal(amp.queueMorph(0.7), null);
    assert.equal(amp.getState().morph, 0.7);
    assert.equal(amp.queueTone({ id: 'short', name: 'Short', slot: 1, presetA: 'fuzz', presetB: 'warm', morph: 0.1 }), null);
    assert.equal(amp.getState().tone.id, 'short');
    assert.equal(amp.getState().queued, null);
  } finally { amp.dispose(); globalThis.AudioContext = originalContext; globalThis.fetch = originalFetch; }
});

test('bar sync defaults off and full tone changes apply immediately during playback', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    assert.equal(amp.getState().quantize, false);
    const playing = amp.play(); amp.context.finishResume(); await playing;
    amp.context.currentTime = 0.3;
    amp.setBypass(true);
    const dynamics = normalizeDynamics({ compressor: { threshold: -38, ratio: 5 }, gate: { threshold: -45 } });
    const tone = { id: 'instant-tone', name: 'Instant tone', slot: 4, presetA: 'fuzz', presetB: 'clean', morph: 0.73, dynamics };
    assert.equal(amp.queueTone(tone), null);
    let state = amp.getState();
    assert.equal(state.queued, null);
    assert.equal(state.presetA, 'fuzz');
    assert.equal(state.presetB, 'clean');
    assert.equal(state.morph, 0.73);
    assert.deepEqual(state.dynamics, dynamics);
    assert.deepEqual(state.tone, completeTone(tone));
    assert.equal(state.bypass, false);
    assert.equal(state.playing, true);
    assert.ok(Math.abs(state.currentTime - 0.3) < 1e-9);
    const future = amp.context.parameters.flatMap(parameter => parameter.events).filter(event => event.time > amp.context.currentTime + 0.02);
    assert.equal(future.length, 0, 'instant selection must schedule no delayed bar change');
    assert.equal(amp.queueMorph(0.1), null);
    assert.equal(amp.getState().morph, 0.1);
    assert.equal(amp.getState().queued, null);
    amp.setQuantize(true);
    state = amp.getState();
    assert.equal(state.quantize, true);
    assert.equal(state.morph, 0.1, 'opting in alone must not change the sound');
    assert.equal(state.queued, null);
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('turning bar sync off applies the complete pending tone now and cancels every stale event', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    amp.setQuantize(true); amp.setBypass(true);
    const playing = amp.play(); amp.context.finishResume(); await playing;
    amp.context.currentTime = 0.3;
    const dynamics = normalizeDynamics({ compressor: { threshold: -40, makeup: 3 }, gate: { enabled: false, hold: 0.2 } });
    const tone = { id: 'pending-tone', name: 'Pending tone', slot: 5, presetA: 'fuzz', presetB: 'warm', morph: 0.84, dynamics };
    const pending = amp.queueTone(tone);
    assert.ok(pending.at > amp.context.currentTime);
    assert.equal(amp.getState().bypass, true);
    amp.context.currentTime = 0.6;
    const position = amp.getState().currentTime;
    amp.setQuantize(false);
    const state = amp.getState();
    assert.equal(state.quantize, false);
    assert.equal(state.queued, null);
    assert.equal(state.presetA, tone.presetA);
    assert.equal(state.presetB, tone.presetB);
    assert.equal(state.morph, tone.morph);
    assert.deepEqual(state.dynamics, dynamics);
    assert.deepEqual(state.tone, completeTone(tone));
    assert.equal(state.bypass, false);
    assert.equal(state.playing, true);
    assert.equal(state.currentTime, position);
    assert.equal(amp.context.parameters.flatMap(parameter => parameter.events).filter(event => event.time > amp.context.currentTime + 0.02).length, 0);
    amp.context.currentTime = pending.at + 0.2;
    assert.deepEqual(amp.getState().tone, completeTone(tone));
    assert.equal(amp.getState().queued, null);
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('turning bar sync off applies a pending morph immediately', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    amp.setQuantize(true);
    const playing = amp.play(); amp.context.finishResume(); await playing;
    amp.context.currentTime = 0.4;
    const pending = amp.queueMorph(1);
    assert.ok(pending.at > amp.context.currentTime);
    amp.context.currentTime = 0.7;
    amp.setQuantize(false);
    assert.equal(amp.getState().morph, 1);
    assert.equal(amp.getState().queued, null);
    assert.equal(amp.context.parameters.flatMap(parameter => parameter.events).filter(event => event.time > amp.context.currentTime + 0.02).length, 0);
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('fist cancellation stays dry when bar sync is subsequently switched off', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    amp.setQuantize(true);
    const playing = amp.play(); amp.context.finishResume(); await playing;
    amp.context.currentTime = 0.3;
    const pending = amp.queueTone({ id: 'canceled', name: 'Canceled tone', slot: 2, presetA: 'fuzz', presetB: 'space', morph: 0.9 });
    amp.context.currentTime = 0.5;
    amp.setBypass(true);
    assert.equal(amp.getState().quantize, true, 'fist does not change the timing preference');
    assert.equal(amp.getState().queued, null);
    amp.setQuantize(false);
    assert.equal(amp.getState().bypass, true);
    assert.equal(amp.getState().presetA, 'warm', 'the canceled tone must not be flushed afterward');
    amp.context.currentTime = pending.at + 1;
    assert.equal(amp.getState().bypass, true);
    assert.equal(amp.getState().queued, null);
    assert.equal(amp._wetGain.gain.events.at(-1).value, 0);
    assert.equal(amp._dryGain.gain.events.at(-1).value, 1);
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('unknown tempo still applies tones immediately while bar sync is opted in', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    amp.setQuantize(true); amp.setTempo(null);
    const playing = amp.play(); amp.context.finishResume(); await playing;
    amp.context.currentTime = 0.3;
    assert.equal(amp.queueTone({ id: 'untimed', name: 'Untimed tone', slot: 1, presetA: 'clean', presetB: 'fuzz', morph: 0.2 }), null);
    assert.equal(amp.getState().tone.id, 'untimed');
    assert.equal(amp.queueMorph(0.8), null);
    assert.equal(amp.getState().morph, 0.8);
    assert.equal(amp.getState().queued, null);
    assert.equal(amp.getState().quantize, true);
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('A/B editors preserve independent settings, reset only their side, and never create audio', () => {
  const amp = new AmpAudio();
  try {
    const originalB = amp.getState().effects.b;
    amp.setEffectParameters('a', { drive: 0.77, tone: 6100, delay: 0.26, feedback: 0.31, reverb: 0.44, delaySync: false, delayTime: 0.45 });
    assert.equal(amp.getState().effects.a.drive, 0.77);
    assert.deepEqual(amp.getState().effects.b, originalB);
    amp.setEffectParameters('b', { tone: 9700 });
    amp.setPair('fuzz', 'space');
    assert.deepEqual(amp.getState().effects.a, effectDefaults('fuzz'), 'changing model A loads its starting parameters');
    assert.equal(amp.getState().effects.b.tone, 9700, 'selecting model A must not erase edits to B');
    amp.resetEffectParameters('b');
    assert.deepEqual(amp.getState().effects.b, effectDefaults('space'));
    const order = ['drive', 'filter', 'delay', 'reverb', 'gate', 'compressor'];
    amp.setEffectOrder(order);
    const state = amp.getState();
    state.effects.a.drive = 0;
    state.order.reverse();
    order.reverse();
    assert.equal(amp.getState().effects.a.drive, 0.86);
    assert.deepEqual(amp.getState().order, ['synth', 'pitch', 'drive', 'filter', 'delay', 'reverb', 'gate', 'compressor']);
    assert.equal(amp.context, null);
    assert.equal(amp.getState().playing, false);
    assert.throws(() => amp.setEffectParameters('c', { drive: 1 }), /A or B/);
    assert.throws(() => amp.resetEffectParameters(null), /A or B/);
  } finally { amp.dispose(); }
});

test('live parameters reach the correct branch and synced delay fits the slowest supported tempo', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    const playing = amp.play(); amp.context.finishResume(); await playing;
    amp.context.currentTime = 0.3;
    amp.setEffectParameters('a', { drive: 1, tone: 200, delay: 0.8, feedback: 0.8, reverb: 0.8, delaySync: false, delayTime: 1.5 });
    assert.equal(amp._chainA.drive.gain.events.at(-1).value, 14);
    assert.equal(amp._chainA.tone.frequency.events.at(-1).value, 200);
    assert.equal(amp._chainA.delayWet.gain.events.at(-1).value, 0.8);
    assert.equal(amp._chainA.feedback.gain.events.at(-1).value, 0.8);
    assert.equal(amp._chainA.reverbWet.gain.events.at(-1).value, 0.8);
    assert.equal(amp._chainB.tone.frequency.value, 6700);
    amp.setEffectParameters('b', { delaySync: true, delayBeats: 2 });
    amp.setTempo(40);
    assert.equal(amp._chainA.delay.delayTime.events.at(-1).value, 1.5, 'manual delay does not move with BPM');
    assert.equal(amp._chainB.delay.delayTime.events.at(-1).value, 3);
    assert.ok(amp._chainB.delay.maxDelayTime >= 3);
    amp.useDemo();
    assert.equal(amp.getState().effects.a.drive, 1, 'switching source preserves the edited sound');
    assert.equal(amp._chainA.delay.delayTime.events.at(-1).value, 1.5);
    assert.ok(Math.abs(amp._chainB.delay.delayTime.events.at(-1).value - 120 / 92) < 1e-9);
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('reordering changes both actual serial paths, preserves global dry bypass, and retires the old graph', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    const playing = amp.play(); amp.context.finishResume(); await playing;
    amp.context.currentTime = 0.3;
    const outgoing = amp._bank;
    const order = ['drive', 'filter', 'delay', 'reverb', 'synth', 'pitch', 'gate', 'compressor'];
    amp.setEffectOrder(order);
    const bank = amp._bank;
    assert.notEqual(bank, outgoing);
    assert.deepEqual(bank.order, order);
    for (const chain of [bank.a, bank.b]) {
      assert.ok(bank.input.connections.includes(chain.stages.drive.input));
      for (let index = 0; index < order.length - 1; index++) {
        assert.ok(chain.stages[order[index]].output.connections.includes(chain.stages[order[index + 1]].input), `${order[index]} must feed ${order[index + 1]}`);
      }
      assert.ok(chain.stages.compressor.output.connections.includes(chain.pathTrim));
      assert.ok(chain.stages.gate.input.connections.includes(chain.gate));
      assert.ok(chain.gate.connections.includes(chain.stages.gate.output));
      for (const stage of ['pitch', 'synth']) {
        assert.ok(chain.stages[stage].input.connections.includes(chain[stage]));
        assert.ok(chain[stage].connections.includes(chain.stages[stage].output));
      }
    }
    assert.notEqual(bank.a.gate, bank.b.gate);
    assert.notEqual(bank.a.compressor, bank.b.compressor);
    assert.deepEqual(amp._dryGain.connections, [amp._limiter]);
    assert.ok(amp._input.connections.includes(amp._dryGain));
    assert.equal(outgoing.disposed, false, 'do not disconnect audio during its fade');
    amp.context.currentTime = 0.4;
    amp.getState();
    assert.equal(outgoing.disposed, true);
    assert.equal(amp._banks.size, 1);
    assert.ok(amp._input.connections.includes(bank.input), 'cleanup must not disconnect the active bank');
    assert.ok(!amp._input.connections.includes(outgoing.input));
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('a queued custom tone prepares complete settings and routing while the current graph remains audible', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    amp.setQuantize(true);
    const playing = amp.play(); amp.context.finishResume(); await playing;
    amp.context.currentTime = 0.3;
    const current = amp._bank;
    const tone = completeTone({ id: 'chopped-space', name: 'Chopped space', slot: 3, presetA: 'space', presetB: 'fuzz', morph: 0.6,
      effects: { a: { tone: 950, delaySync: false, delayTime: 0.42, feedback: 0.7, reverb: 0.8 }, b: { drive: 0.44, delay: 0.35 } },
      order: ['compressor', 'drive', 'filter', 'delay', 'reverb', 'gate'], dynamics: { gate: { threshold: -28, release: 0.04 } } });
    const expected = structuredClone(tone);
    const queued = amp.queueTone(tone);
    const incoming = amp._queuedBank;
    tone.effects.a.tone = 12000;
    queued.tone.order.reverse();
    queued.tone.effects.a.delayTime = 1.5;
    assert.equal(amp._bank, current);
    assert.equal(amp.getState().effects.a.tone, 3900);
    assert.deepEqual(incoming.order, expected.order);
    assert.equal(incoming.a.tone.frequency.value, 950);
    assert.equal(incoming.a.delay.delayTime.value, 0.42);
    assert.equal(incoming.a.gate.parameters.get('threshold').value, -28);
    assert.ok(incoming.a.stages.reverb.output.connections.includes(incoming.a.stages.gate.input));
    assert.ok(incoming.output.gain.events.some(event => event.kind === 'ramp' && event.time === queued.at + 0.012 && event.value === 1));
    assert.ok(current.output.gain.events.some(event => event.kind === 'ramp' && event.time === queued.at + 0.012 && event.value === 0));
    amp.context.currentTime = queued.at + 0.001;
    const state = amp.getState();
    assert.deepEqual(state.tone, expected);
    assert.deepEqual(state.effects, expected.effects);
    assert.deepEqual(state.order, expected.order);
    assert.equal(amp._bank, incoming);
    assert.equal(current.disposed, false, 'the old graph still has its scheduled final fade');
    amp.context.currentTime += 0.1;
    amp.getState();
    assert.equal(current.disposed, true);
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('editing parameters or routing cancels a pending bank without a later bypass exit', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    amp.setQuantize(true); amp.setBypass(true);
    const playing = amp.play(); amp.context.finishResume(); await playing;
    amp.context.currentTime = 0.3;
    const tone = { id: 'pending-route', name: 'Pending route', slot: 2, presetA: 'fuzz', presetB: 'space', morph: 0.7, order: ['drive', 'filter', 'delay', 'reverb', 'gate', 'compressor'] };
    const queued = amp.queueTone(tone);
    const first = amp._queuedBank;
    amp.context.currentTime = 0.5;
    amp.setEffectParameters('a', { drive: 0.32 });
    assert.equal(first.disposed, true);
    assert.equal(amp.getState().queued, null);
    assert.equal(amp.getState().bypass, true);
    assert.deepEqual(amp.getState().order, [...DEFAULT_ORDER]);
    amp.queueTone(tone);
    const second = amp._queuedBank;
    const manualOrder = ['compressor', 'gate', 'filter', 'drive', 'reverb', 'delay'];
    amp.setEffectOrder(manualOrder);
    assert.equal(second.disposed, true);
    assert.equal(amp.getState().queued, null);
    amp.context.currentTime = queued.at + 1;
    const state = amp.getState();
    assert.equal(state.bypass, true);
    assert.equal(state.effects.a.drive, 0.32);
    assert.deepEqual(state.order, ['compressor', 'gate', 'filter', 'synth', 'pitch', 'drive', 'reverb', 'delay']);
    assert.equal(amp._wetGain.gain.events.at(-1).value, 0);
    assert.equal(amp._dryGain.gain.events.at(-1).value, 1);
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('rapid reordering coalesces graph construction and leaves no connected retired banks', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    const playing = amp.play(); amp.context.finishResume(); await playing;
    amp.context.currentTime = 0.3;
    for (let index = 1; index <= 40; index++) {
      const offset = index % DEFAULT_ORDER.length;
      amp.setEffectOrder([...DEFAULT_ORDER.slice(offset), ...DEFAULT_ORDER.slice(0, offset)]);
      assert.ok(amp._banks.size <= 3, 'rapid input may retain only the old, fading-in, and waiting banks');
    }
    amp.setQuantize(true);
    amp.queueTone({ id: 'next', name: 'Next', slot: 1, presetA: 'clean', presetB: 'fuzz', morph: 0.1 });
    assert.ok(amp._banks.size <= 4, 'one additional graph may be staged for the next bar');
    amp.setBypass(true);
    amp.context.currentTime = 0.6;
    amp.getState();
    assert.equal(amp._banks.size, 1);
    assert.deepEqual(new Set(amp._input.connections), new Set([amp._dryGain, amp._bank.input]));
    amp.dispose();
    assert.equal(amp._banks.size, 0);
    assert.equal(amp._input.connections.length, 0);
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('routing and dynamics edited during worklet startup attach the latest settings without reviving paused audio', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    amp._ensureContext();
    let finishModule;
    amp.context.audioWorklet.addModule = () => new Promise(resolve => { finishModule = resolve; });
    const playing = amp.play();
    amp.context.finishResume();
    amp.setEffectOrder(['drive', 'filter', 'delay', 'reverb', 'gate', 'compressor']);
    amp.setDynamics({ gate: { threshold: -30 }, compressor: { ratio: 6 } });
    amp.setEffectParameters('b', { tone: 4500, synthEnabled: true, synthWave: 'sine', synthWave2: 'pulse', synthOctave2: -1, synthDetune: 12, pitchEnabled: true, pitchSemitones: -7, pitchCents: -25 });
    amp.pause();
    finishModule();
    assert.equal(await playing, false);
    assert.equal(amp.context.sources.length, 0);
    for (const chain of [amp._bank.a, amp._bank.b]) {
      assert.equal(chain.gate.parameters.get('threshold').value, -30);
      assert.equal(chain.compressor.ratio.events.at(-1).value, 6);
    }
    assert.equal(amp._bank.b.tone.frequency.events.at(-1).value, 4500);
    assert.equal(amp._bank.b.synth.parameters.get('enabled').value, 1);
    assert.equal(amp._bank.b.synth.parameters.get('wave').value, 3);
    assert.equal(amp._bank.b.synth.parameters.get('wave2').value, 1);
    assert.equal(amp._bank.b.synth.parameters.get('octave2').value, -1);
    assert.equal(amp._bank.b.synth.parameters.get('detune').value, 12);
    assert.equal(amp._bank.b.pitch.parameters.get('semitones').value, -7);
    assert.equal(amp._bank.b.pitch.parameters.get('cents').value, -25);
    assert.equal(amp.getState().playing, false);
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('legacy sounds attach transparent synth and pitch processors in both branches', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    const playing = amp.play(); amp.context.finishResume(); await playing;
    for (const chain of [amp._chainA, amp._chainB]) {
      assert.equal(chain.pitch.parameters.get('enabled').value, 0);
      assert.equal(chain.synth.parameters.get('enabled').value, 0);
      assert.ok(chain.stages.compressor.output.connections.includes(chain.stages.synth.input));
      assert.ok(chain.stages.synth.output.connections.includes(chain.stages.pitch.input));
      assert.ok(chain.stages.pitch.output.connections.includes(chain.stages.drive.input));
    }
    assert.notEqual(amp._chainA.synth, amp._chainB.synth);
    assert.notEqual(amp._chainA.pitch, amp._chainB.pitch);
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('two-oscillator and independent pitch controls automate only the edited A/B branch', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    const playing = amp.play(); amp.context.finishResume(); await playing;
    amp.context.currentTime = 0.3;
    amp.setEffectParameters('a', {
      synthEnabled: true, synthMix: 0.83, synthWave: 'triangle', synthOctave: 1,
      synthWave2: 'sine', synthOctave2: -1, synthDetune: -17, synthOscMix: 0.6,
      synthCutoff: 1800, synthResonance: 2.1, synthAttack: 0.06, synthRelease: 0.4, synthGlide: 0.08,
      pitchEnabled: true, pitchSemitones: -7, pitchCents: 25, pitchMix: 0.45,
    });
    const synth = { enabled: 1, mix: 0.83, wave: 2, octave: 1, wave2: 3, octave2: -1, detune: -17, oscMix: 0.6, cutoff: 1800, resonance: 2.1, attack: 0.06, release: 0.4, glide: 0.08 };
    for (const [key, value] of Object.entries(synth)) {
      const event = amp._chainA.synth.parameters.get(key).events.at(-1);
      assert.equal(event.value, value, key);
      assert.equal(event.kind, ['wave', 'wave2', 'octave', 'octave2'].includes(key) ? 'value' : 'target', key);
    }
    for (const [key, value] of Object.entries({ enabled: 1, semitones: -7, cents: 25, mix: 0.45 })) {
      assert.equal(amp._chainA.pitch.parameters.get(key).events.at(-1).value, value, key);
    }
    assert.equal(amp._chainB.synth.parameters.get('enabled').value, 0);
    assert.equal(amp._chainB.pitch.parameters.get('enabled').value, 0);
    assert.equal(amp._chainB.synth.parameters.get('wave2').events.length, 0);
    amp.setMorph(0.7);
    assert.ok(Math.abs(amp._chainA.blend.gain.events.at(-1).value - 0.3) < 1e-12);
    assert.equal(amp._chainB.blend.gain.events.at(-1).value, 0.7);
    assert.equal(amp.getState().effects.a.synthOscMix, 0.6, 'A/B morph cannot overwrite oscillator balance');
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('a fully shifted pedal before the synth uses an inaudible clean reference with the correct pitch offset', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    const playing = amp.play(); amp.context.finishResume(); await playing;
    amp.context.currentTime = 0.3;
    amp.setEffectParameters('a', { synthEnabled: true, pitchEnabled: true, pitchMix: 1, pitchSemitones: -12, pitchCents: 25 });
    assert.equal(amp._chainA.synth.parameters.get('trackingReference').events.at(-1).value, 0, 'default synth-first route needs no offset');
    amp.setEffectOrder(['gate', 'compressor', 'pitch', 'synth', 'drive', 'filter', 'delay', 'reverb']);
    const bank = amp._bank, chain = bank.a;
    assert.equal(chain.synth.numberOfInputs, 2);
    assert.equal(chain.pitch.numberOfInputs, 1);
    assert.equal(chain.synth.parameters.get('trackingReference').value, 1);
    assert.equal(chain.synth.parameters.get('trackingSemitones').value, -11.75);
    assert.equal(bank.b.synth.parameters.get('trackingReference').value, 0, 'other branch keeps its own pitch settings');
    assert.ok(bank.input.connectionDetails.some(connection => connection.node === chain.synth && connection.input === 1 && connection.output === 0), 'clean bank audio feeds analysis input 1');
    assert.deepEqual(chain.stages.synth.input.connectionDetails, [{ node: chain.synth, output: 0, input: 0 }], 'processed audio remains on the main input');
    assert.deepEqual(chain.synth.connections, [chain.stages.synth.output], 'reference never gets a parallel audible output');
    amp.setEffectParameters('a', { pitchMix: 0.5 });
    assert.equal(chain.synth.parameters.get('trackingReference').events.at(-1).value, 0, 'mixed dry/shifted fundamentals use the normal detector');
    amp.setEffectParameters('a', { pitchMix: 1, pitchCents: -37 });
    assert.equal(chain.synth.parameters.get('trackingReference').events.at(-1).value, 1);
    assert.equal(chain.synth.parameters.get('trackingSemitones').events.at(-1).value, -12.37);
    amp.setEffectParameters('a', { correctionEnabled: true });
    assert.equal(chain.synth.parameters.get('trackingReference').events.at(-1).value, 0, 'the browser synth must hear dynamically corrected audio instead of a fixed transposition reference');
    amp.setEffectParameters('a', { correctionNotes: Array(12).fill(false) });
    assert.equal(chain.synth.parameters.get('trackingReference').events.at(-1).value, 1, 'an empty keyboard preserves the ordinary manual transpose reference');
    amp.setEffectParameters('a', { correctionNotes: Array(12).fill(true), correctionAmount: 0 });
    assert.equal(chain.synth.parameters.get('trackingReference').events.at(-1).value, 1, 'zero correction amount cannot change manual routing');
    amp.setEffectParameters('a', { correctionEnabled: false, correctionAmount: 1 });
    amp.setEffectParameters('a', { pitchEnabled: false });
    assert.equal(chain.synth.parameters.get('trackingReference').events.at(-1).value, 0);
    amp.setEffectParameters('a', { pitchEnabled: true });
    amp.setEffectOrder(['gate', 'compressor', 'pitch', 'delay', 'reverb', 'synth', 'drive', 'filter']);
    amp.setEffectParameters('a', { delay: 0.4, reverb: 0 });
    assert.equal(amp._chainA.synth.parameters.get('trackingReference').events.at(-1).value, 0, 'upstream echoes must remain audible to the detector after the original note ends');
    amp.setEffectParameters('a', { delay: 0, reverb: 0.4 });
    assert.equal(amp._chainA.synth.parameters.get('trackingReference').events.at(-1).value, 0, 'upstream reverb histories also need ordinary tracking');
    amp.setEffectParameters('a', { delay: 0, reverb: 0 });
    assert.equal(amp._chainA.synth.parameters.get('trackingReference').events.at(-1).value, 1, 'inaudible ambience stages do not disable clean tracking');
    amp.setEffectOrder(DEFAULT_ORDER);
    assert.equal(amp._chainA.synth.parameters.get('trackingReference').value, 0, 'reordering cannot apply the pitch pedal twice');
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('correction controls and keyboard reach only the edited audio branch and use discrete note changes', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    const playing = amp.play(); amp.context.finishResume(); await playing;
    const notes = Array.from({ length: 12 }, (_, note) => [0, 4, 7].includes(note));
    amp.setEffectParameters('b', { correctionEnabled: true, correctionAmount: 0.8, correctionSpeed: 0.18, correctionNotes: notes });
    const parameters = amp._chainB.pitch.parameters;
    assert.equal(parameters.get('correctionEnabled').events.at(-1).value, 1);
    assert.equal(parameters.get('correctionEnabled').events.at(-1).kind, 'value');
    assert.equal(parameters.get('correctionAmount').events.at(-1).value, 0.8);
    assert.equal(parameters.get('correctionSpeed').events.at(-1).value, 0.18);
    for (let note = 0; note < 12; note++) {
      const event = parameters.get(`correctionNote${note}`).events.at(-1);
      assert.equal(event.value, Number(notes[note]));
      assert.equal(event.kind, 'value', 'note exclusions take effect as booleans, without a fractional target');
      assert.equal(amp._chainA.pitch.parameters.get(`correctionNote${note}`).value, 1);
    }
    assert.equal(amp._chainA.pitch.parameters.get('correctionEnabled').value, 0);
    notes.fill(false);
    const snapshot = amp.getState();
    assert.deepEqual(snapshot.effects.b.correctionNotes, [true, false, false, false, true, false, false, true, false, false, false, false]);
    snapshot.effects.b.correctionNotes.fill(false);
    assert.equal(amp.getState().effects.b.correctionNotes[0], true, 'returned state cannot mutate the sounding keyboard');
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('a queued correction-only sound warms its existing pitch stage before the cue', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    const playing = amp.play(); amp.context.finishResume(); await playing;
    amp.context.currentTime = 0.3;
    amp.setQuantize(true);
    amp.queueTone({ id: 'corrected', name: 'Corrected', slot: 1, presetA: 'clean', presetB: 'clean', morph: 0,
      effects: { a: { correctionEnabled: true, correctionNotes: Array.from({ length: 12 }, (_, note) => note === 9) } } });
    const incoming = amp._queuedBank;
    assert.ok(incoming);
    assert.equal(incoming.a.pitch.parameters.get('enabled').value, 0, 'manual transpose stays off');
    assert.equal(incoming.a.pitch.parameters.get('correctionEnabled').value, 1);
    assert.equal(incoming.a.pitch.parameters.get('correctionNote9').value, 1);
    assert.equal(incoming.a.pitch.parameters.get('correctionNote0').value, 0);
    assert.ok(incoming.input.gain.events.some(event => event.time === 0.3 && event.value === 1), 'the muted incoming stage gets input history to acquire a note');
    assert.equal(amp._chainA.pitch.parameters.get('correctionEnabled').value, 0, 'the current sound is unchanged before the cue');
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('queued synth and pitch settings are complete and bypass cancels the prepared processors', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    amp.setQuantize(true);
    const playing = amp.play(); amp.context.finishResume(); await playing;
    amp.context.currentTime = 0.3;
    amp.queueTone({ id: 'synth-transition', name: 'Synth transition', slot: 2,
      presetA: 'clean', presetB: 'space', morph: 0.8,
      effects: { b: { synthEnabled: true, synthWave: 'saw', synthWave2: 'saw', synthDetune: 9, synthOscMix: 0.5, pitchEnabled: true, pitchSemitones: -12, pitchCents: -10 } },
    });
    const incoming = amp._queuedBank;
    assert.equal(incoming.b.synth.parameters.get('enabled').value, 1);
    assert.equal(incoming.b.synth.parameters.get('wave2').value, 0);
    assert.equal(incoming.b.synth.parameters.get('detune').value, 9);
    assert.equal(incoming.b.pitch.parameters.get('semitones').value, -12);
    assert.ok(incoming.input.gain.events.some(event => event.time === 0.3 && event.value === 1), 'queued pitch/synth gets source history before its silent bank fades in');
    assert.ok(incoming.output.gain.events.some(event => event.time === 0.3 && event.value === 0), 'prewarming must not make the cue audible early');
    assert.equal(amp._chainB.synth.parameters.get('enabled').value, 0);
    amp.setBypass(true);
    assert.equal(incoming.disposed, true);
    assert.equal(incoming.b.synth.connections.length, 0);
    assert.equal(incoming.b.pitch.connections.length, 0);
    assert.equal(incoming.b.synth.onprocessorerror, null);
    for (const processor of [incoming.b.synth, incoming.b.pitch, incoming.b.gate]) {
      assert.deepEqual(processor.port.messages, [{ type: 'dispose' }]);
      assert.equal(processor.port.closed, true);
    }
    assert.equal(amp.getState().queued, null);
    assert.deepEqual(amp._dryGain.connections, [amp._limiter]);
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('a failed synth processor pauses playback and reports the stopped effect', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    const playing = amp.play(); amp.context.finishResume(); await playing;
    amp._chainA.synth.onprocessorerror();
    assert.equal(amp.getState().playing, false);
    assert.match(amp.getState().dynamicsError, /guitar synth stopped/);
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});


test('Single mode uses only A while retaining B and the saved blend across mode changes', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    amp.queueTone({ presetA: 'fuzz', presetB: 'space', morph: 0.72, mode: 'blend' });
    const playing = amp.play(); amp.context.finishResume(); await playing;
    const before = amp.getState();
    amp.setMode('single');
    assert.equal(amp.getState().mode, 'single');
    assert.equal(amp.getState().morph, 0.72);
    assert.deepEqual(amp.getState().effects.b, before.effects.b);
    assert.equal(amp._chainA.blend.gain.events.at(-1).value, 1);
    assert.equal(amp._chainB.blend.gain.events.at(-1).value, 0);
    // A programmatic/automated Morph change must never unmute hidden B.
    amp.setMorph(0.91);
    assert.equal(amp._chainA.blend.gain.events.at(-1).value, 1);
    assert.equal(amp._chainB.blend.gain.events.at(-1).value, 0);
    amp.setMode('blend');
    assert.equal(amp.getState().morph, 0.91);
    assert.equal(amp._chainB.blend.gain.events.at(-1).value, 0.91);
    assert.deepEqual(amp.getState().effects.b, before.effects.b);
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('Single mode is honored by initial graphs, queued tones, and canceled Morph cues', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    amp.queueTone({ presetA: 'warm', presetB: 'fuzz', morph: 0.8, mode: 'single' });
    const playing = amp.play(); amp.context.finishResume(); await playing;
    assert.equal(amp._chainA.blend.gain.value, 1);
    assert.equal(amp._chainB.blend.gain.value, 0);
    amp.setQuantize(true); amp.context.currentTime = 0.3;
    const morphCue = amp.queueMorph(1);
    assert.ok(morphCue);
    assert.equal(amp._chainA.blend.gain.events.at(-1).value, 1);
    assert.equal(amp._chainB.blend.gain.events.at(-1).value, 0);
    amp.cancelQueued();
    assert.equal(amp._chainA.blend.gain.events.at(-1).value, 1);
    assert.equal(amp._chainB.blend.gain.events.at(-1).value, 0);
    const toneCue = amp.queueTone({ presetA: 'clean', presetB: 'space', morph: 0.9, mode: 'single', slot: 4 });
    assert.equal(amp._queuedBank.a.blend.gain.value, 1);
    assert.equal(amp._queuedBank.b.blend.gain.value, 0);
    amp.context.currentTime = toneCue.at + 0.02;
    assert.equal(amp.getState().mode, 'single');
    assert.equal(amp.getState().morph, 0.9);
    assert.equal(amp.getState().tone.slot, 4);
    amp.setMode('blend');
    assert.equal(amp._chainB.blend.gain.events.at(-1).value, 0.9);
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});

test('pitch readings follow the visible active chain and reject stale, hidden, retired, and paused updates', async () => {
  const previous = globalThis.AudioContext;
  globalThis.AudioContext = AudioContextFixture;
  const amp = new AmpAudio();
  try {
    amp.setPitchMonitorSide('a');
    assert.equal(amp.context, null, 'opening a meter cannot start an audio context');
    const playing = amp.play(); amp.context.finishResume(); await playing;
    const before = amp.getState();
    const a = amp._bank.a, b = amp._bank.b;
    const deliver = (chain, values = {}) => chain.pitch.port.onmessage?.({ data: {
      type: 'pitch-reading', epoch: chain.pitchMonitorEpoch, frequency: 435, confidence: 0.99,
      targetNote: 69, audioTime: amp.context.currentTime, ...values,
    } });
    assert.equal(a.pitch.port.messages.at(-1).enabled, true);
    assert.equal(b.pitch.port.messages.length, 0);
    deliver(a);
    assert.deepEqual(amp.getPitchReading('a'), { frequency: 435, confidence: 0.99, targetNote: -1 });
    assert.deepEqual(amp.getState(), before, 'telemetry is absent from all persistent sound state');
    amp.setEffectParameters('a', { correctionEnabled: true });
    assert.equal(amp.getPitchReading('a').targetNote, 69);
    const allowed = Array(12).fill(true); allowed[9] = false;
    amp.setEffectParameters('a', { correctionNotes: allowed });
    assert.equal(amp.getPitchReading('a').targetNote, -1, 'a newly excluded target cannot linger');
    deliver(a, { targetNote: 68 }); assert.equal(amp.getPitchReading('a').targetNote, 68);
    amp.setEffectParameters('a', { pitchMix: 0 }); assert.equal(amp.getPitchReading('a').targetNote, -1);
    a.pitchReading.receivedAt -= 251; assert.equal(amp.getPitchReading('a'), null);
    deliver(a, { audioTime: amp.context.currentTime - 0.3 }); assert.equal(amp.getPitchReading('a'), null);
    deliver(a, { frequency: NaN }); assert.equal(amp.getPitchReading('a'), null);
    amp.setPitchMonitorSide('b');
    assert.equal(a.pitch.port.messages.at(-1).enabled, false);
    deliver(a); assert.equal(amp.getPitchReading('a'), null);
    deliver(b, { frequency: 330 }); assert.equal(amp.getPitchReading('b').frequency, 330);
    amp.setPitchMonitorSide('a');
    const epoch = a.pitchMonitorEpoch;
    deliver(a, { epoch: epoch - 2 }); assert.equal(amp.getPitchReading('a'), null);
    deliver(a); assert.ok(amp.getPitchReading('a'));
    amp.setEffectOrder([...DEFAULT_ORDER].reverse());
    assert.notEqual(amp._bank.a, a);
    deliver(a); assert.equal(amp.getPitchReading('a'), null, 'retired banks cannot update the new sound meter');
    deliver(amp._bank.a); assert.ok(amp.getPitchReading('a'));
    amp.setBypass(true); assert.equal(amp.getPitchReading('a'), null);
    amp.setBypass(false); deliver(amp._bank.a);
    amp.pause(); assert.equal(amp.getPitchReading('a'), null);
    assert.equal(amp._bank.a.pitch.port.messages.at(-1).enabled, false);
    amp.setPitchMonitorSide(null);
  } finally { amp.dispose(); globalThis.AudioContext = previous; }
});
