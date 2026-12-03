// Browser-local sound engine. No audio, camera frames, or imported files are uploaded.
// The included riff is synthesized for this demo; it is not a Jesse recording.
import { normalizeDynamics } from './dynamics.js';

export const PRESETS = Object.freeze([
  { id: 'clean', name: 'Glass', description: 'Clear, bright, and close.', drive: 0, tone: 8800, delay: 0, feedback: 0, reverb: 0.06 },
  { id: 'warm', name: 'Warm room', description: 'Soft overdrive and a little room.', drive: 0.24, tone: 3900, delay: 0.08, feedback: 0.19, reverb: 0.15 },
  { id: 'fuzz', name: 'Velvet fuzz', description: 'Thick fuzz with a rounded edge.', drive: 0.86, tone: 2700, delay: 0.07, feedback: 0.16, reverb: 0.10 },
  { id: 'space', name: 'Orbit', description: 'Dotted-eighth echoes and a wide tail.', drive: 0.08, tone: 6700, delay: 0.39, feedback: 0.47, reverb: 0.40 },
]);

const DEMO_BPM = 92;
const DEMO_RATE = 44100;
const MAX_FILE_BYTES = 30 * 1024 * 1024;
const MAX_FILE_SECONDS = 120;
const clamp = (value, min = 0, max = 1) => Math.min(max, Math.max(min, Number.isFinite(Number(value)) ? Number(value) : min));
const presetById = id => PRESETS.find(preset => preset.id === id);
const demoMetadata = () => ({ id: 'workshop-riff', title: 'Workshop riff', artist: 'Synthesized demo · not a recorded song', kind: 'demo', bpm: DEMO_BPM, bars: 4, beatAnchor: { time: 0, beat: 0 }, tempoApproximate: false, spotifyUrl: null });

// Convex gain weights keep correlated A/B paths from becoming louder at the center.
export function mixGains(morph) {
  const value = clamp(morph);
  return [1 - value, value];
}

export function nextBarTime(now, origin, bpm, beatsPerBar = 4, minimumLead = 0.065) {
  if (!Number.isFinite(bpm) || bpm <= 0 || !Number.isFinite(now) || !Number.isFinite(origin)) return now;
  const barSeconds = beatsPerBar * 60 / bpm;
  return origin + Math.ceil((now + minimumLead - origin) / barSeconds) * barSeconds;
}

// Restart the cue grid at each loop, preserving a recording's pickup phase.
// downbeatOffset is the audio position of beat one, and can precede the file.
// Returning now explicitly requests immediate application when no downbeat can
// exist inside a very short anchored loop; the file seam is never invented as one.
export function nextLoopBarTime(now, origin, bpm, duration, beatsPerBar = 4, minimumLead = 0.065, downbeatOffset = 0) {
  if (!Number.isFinite(duration) || duration <= 0) return nextBarTime(now, origin, bpm, beatsPerBar, minimumLead);
  if (!Number.isFinite(bpm) || bpm <= 0) return now;
  const barSeconds = beatsPerBar * 60 / bpm;
  const offset = Number.isFinite(downbeatOffset) ? downbeatOffset : 0;
  let firstDownbeat = ((offset % barSeconds) + barSeconds) % barSeconds;
  if (firstDownbeat < 1e-9 || barSeconds - firstDownbeat < 1e-9) firstDownbeat = 0;
  if (firstDownbeat >= duration - 1e-9) return now;
  const earliest = now + minimumLead;
  const cycle = Math.max(0, Math.floor((earliest - origin) / duration));
  const loopOrigin = origin + cycle * duration;
  const barIndex = Math.max(0, Math.ceil((earliest - loopOrigin - firstDownbeat - 1e-9) / barSeconds));
  const candidate = loopOrigin + firstDownbeat + barIndex * barSeconds;
  if (candidate < loopOrigin + duration - 1e-9) return candidate;
  return loopOrigin + duration + firstDownbeat;
}

function randomGenerator(seed) {
  let value = seed >>> 0;
  return () => {
    value ^= value << 13; value ^= value >>> 17; value ^= value << 5;
    return (value >>> 0) / 4294967296;
  };
}

/** Original, deterministic four-bar plucked-string phrase, with circular note tails. */
export function synthesizeDemo(sampleRate = DEMO_RATE) {
  const seconds = 16 * 60 / DEMO_BPM;
  const length = Math.round(seconds * sampleRate);
  const channels = [new Float32Array(length), new Float32Array(length)];
  const secondsPerBeat = 60 / DEMO_BPM;
  const chords = [
    { bass: 40, notes: [52, 59, 64, 67, 71, 67, 64, 59] },
    { bass: 36, notes: [48, 55, 59, 64, 67, 64, 59, 55] },
    { bass: 43, notes: [55, 59, 62, 67, 69, 67, 62, 59] },
    { bass: 38, notes: [50, 57, 62, 64, 69, 64, 62, 57] },
  ];
  function pluck(midi, beat, amplitude, pan, seed) {
    const frequency = 440 * 2 ** ((midi - 69) / 12);
    const period = Math.max(8, Math.round(sampleRate / frequency - 0.5));
    const delay = new Float32Array(period);
    const random = randomGenerator(seed);
    let previous = 0;
    for (let index = 0; index < period; index++) {
      previous = (random() * 2 - 1) * 0.68 + previous * 0.32;
      delay[index] = previous;
    }
    const start = Math.round(beat * secondsPerBeat * sampleRate);
    const duration = Math.round(sampleRate * (midi < 46 ? 3.6 : 2.75));
    const left = Math.sqrt((1 - pan) / 2);
    const right = Math.sqrt((1 + pan) / 2);
    let cursor = 0;
    for (let index = 0; index < duration; index++) {
      const next = (cursor + 1) % period;
      const signal = delay[cursor];
      delay[cursor] = 0.4975 * (signal + delay[next]);
      cursor = next;
      const time = index / sampleRate;
      const attack = Math.min(1, time / 0.004);
      const release = Math.min(1, (duration - index) / (sampleRate * 0.09));
      const body = Math.sin(2 * Math.PI * frequency * time) * Math.exp(-time * 2.4) * 0.055;
      const sample = (signal + body) * attack * release * amplitude;
      const position = (start + index) % length;
      channels[0][position] += sample * left;
      channels[1][position] += sample * right;
    }
  }
  chords.forEach((chord, bar) => {
    pluck(chord.bass, bar * 4, 0.65, 0, 7907 + bar * 89);
    pluck(chord.bass + 12, bar * 4 + 2, 0.25, -0.1, 9743 + bar * 101);
    chord.notes.forEach((note, step) => {
      const humanOffset = step % 2 ? 0.025 : 0;
      pluck(note, bar * 4 + step * 0.5 + humanOffset, step % 2 ? 0.58 : 0.72, step % 2 ? 0.22 : -0.22, 1889 + bar * 1009 + step * 197);
    });
  });
  let peak = 0;
  for (const channel of channels) for (const value of channel) peak = Math.max(peak, Math.abs(value));
  const trim = peak ? 0.56 / peak : 1;
  for (const channel of channels) for (let index = 0; index < channel.length; index++) channel[index] *= trim;
  return { channels, sampleRate, duration: length / sampleRate };
}

function makeWaveform(channels, points = 160) {
  const peaks = new Float32Array(points);
  const length = channels[0].length;
  for (let point = 0; point < points; point++) {
    const start = Math.floor(point * length / points);
    const end = Math.floor((point + 1) * length / points);
    let peak = 0;
    for (let index = start; index < end; index += Math.max(1, Math.floor((end - start) / 192))) {
      for (const channel of channels) peak = Math.max(peak, Math.abs(channel[index]));
    }
    peaks[point] = peak;
  }
  return peaks;
}

function hold(parameter, time) {
  if (typeof parameter.cancelAndHoldAtTime === 'function') parameter.cancelAndHoldAtTime(time);
  else {
    const value = parameter.value;
    parameter.cancelScheduledValues(time);
    parameter.setValueAtTime(value, time);
  }
}

function smooth(parameter, value, time, seconds = 0.025) {
  hold(parameter, time);
  parameter.setTargetAtTime(value, time, seconds);
}

function saturationCurve() {
  const curve = new Float32Array(4097);
  for (let index = 0; index < curve.length; index++) {
    const x = index * 2 / (curve.length - 1) - 1;
    curve[index] = Math.tanh(x * 2.1) / Math.tanh(2.1);
  }
  return curve;
}

function safetyCurve() {
  const curve = new Float32Array(4097);
  for (let index = 0; index < curve.length; index++) {
    const x = index * 2 / (curve.length - 1) - 1;
    const absolute = Math.abs(x);
    curve[index] = Math.sign(x) * (absolute <= 0.72 ? absolute : 0.72 + 0.16 * Math.tanh((absolute - 0.72) / 0.16));
  }
  return curve;
}

export class AmpAudio {
  constructor() {
    this.context = null;
    this.playing = false;
    this.morph = 0.25;
    this.presetA = 'warm';
    this.presetB = 'space';
    this.tone = null;
    this.dynamics = normalizeDynamics();
    this.bypass = false;
    this.quantize = false;
    this.volume = 0.6;
    this.bpm = DEMO_BPM;
    this.beatsPerBar = 4;
    this.source = demoMetadata();
    this._demo = synthesizeDemo();
    this._duration = this._demo.duration;
    this._waveform = makeWaveform(this._demo.channels);
    this._buffer = null;
    this._node = null;
    this._offset = 0;
    this._origin = 0;
    this._queued = null;
    this._disposed = false;
    this._playGeneration = 0;
    this._loadGeneration = 0;
    this._level = 0;
    this._nodes = [];
    this._gate = null;
    this._dynamicsPromise = null;
    this._dynamicsError = null;
    this._recordingUrl = null;
    this._recordingCache = new Map();
    this._sourceLoad = null;
    this._sourceAbort = null;
    this._loadingSource = false;
    this._sourceError = null;
  }

  _ensureContext() {
    if (this._disposed) throw new Error('This audio session has closed. Reload the playground to start again.');
    if (this.context) return this.context;
    const Context = globalThis.AudioContext || globalThis.webkitAudioContext;
    if (!Context) throw new Error('This browser does not support Web Audio. Try a current version of Safari, Chrome, or Firefox.');
    this.context = new Context({ latencyHint: 'interactive' });
    const context = this.context;
    const node = value => { this._nodes.push(value); return value; };
    this._input = node(context.createGain());
    this._input.gain.value = 0.72;
    this._sum = node(context.createGain());
    this._wetGain = node(context.createGain());
    this._dryGain = node(context.createGain());
    this._transport = node(context.createGain());
    this._transport.gain.value = 0;
    this._postGate = node(context.createGain());
    this._effectsInput = node(context.createGain());
    this._compressor = node(context.createDynamicsCompressor());
    this._compressor.knee.value = 6;
    this._compressorMakeup = node(context.createGain());
    this._compressorWet = node(context.createGain());
    this._compressorDry = node(context.createGain());
    this._limiter = node(context.createWaveShaper());
    this._limiter.curve = safetyCurve();
    this._limiter.oversample = '2x';
    this._master = node(context.createGain());
    this._master.gain.value = this.volume;
    this._analyser = node(context.createAnalyser());
    this._analyser.fftSize = 256;
    this._analyser.smoothingTimeConstant = 0.7;
    this._meterData = new Float32Array(this._analyser.fftSize);
    this._input.connect(this._dryGain);
    // Clean comparison skips tone effects and compression. The final peak guard
    // and master volume remain shared output protection.
    this._dryGain.connect(this._limiter);
    this._wetGain.connect(this._sum);
    this._sum.connect(this._limiter);
    // The worklet connects input → postGate only after its module has loaded.
    this._postGate.connect(this._compressor);
    this._compressor.connect(this._compressorMakeup);
    this._compressorMakeup.connect(this._compressorWet);
    this._compressorWet.connect(this._effectsInput);
    this._postGate.connect(this._compressorDry);
    this._compressorDry.connect(this._effectsInput);
    this._limiter.connect(this._master);
    this._master.connect(this._transport);
    this._transport.connect(this._analyser);
    this._analyser.connect(context.destination);
    this._impulse = this._makeImpulse(context);
    this._chainA = this._makeChain(context, node);
    this._chainB = this._makeChain(context, node);
    this._applyPreset(this._chainA, this.presetA);
    this._applyPreset(this._chainB, this.presetB);
    const [a, b] = mixGains(this.morph);
    this._chainA.blend.gain.value = a;
    this._chainB.blend.gain.value = b;
    this._wetGain.gain.value = this.bypass ? 0 : 1;
    this._dryGain.gain.value = this.bypass ? 1 : 0;
    this._applyDynamics(this.dynamics);
    this._ensureBuffer();
    return context;
  }

  async _prepareDynamics() {
    if (this._disposed) return false;
    const context = this._ensureContext();
    if (this._gate) return true;
    if (this._dynamicsPromise) return this._dynamicsPromise;
    if (!context.audioWorklet?.addModule || !globalThis.AudioWorkletNode) {
      this._dynamicsError = 'This browser cannot run the noise gate. Open the playground over HTTPS in a current Safari, Chrome, or Firefox.';
      throw new Error(this._dynamicsError);
    }
    this._dynamicsPromise = (async () => {
      await context.audioWorklet.addModule(new URL('./gate-worklet.js', import.meta.url).href);
      if (this._disposed || context.state === 'closed') return false;
      const gate = new AudioWorkletNode(context, 'amp-linked-noise-gate', {
        numberOfInputs: 1, numberOfOutputs: 1, outputChannelCount: [2],
        channelCount: 2, channelCountMode: 'explicit', channelInterpretation: 'speakers',
        parameterData: { ...this.dynamics.gate, enabled: this.dynamics.gate.enabled ? 1 : 0 },
      });
      gate.onprocessorerror = () => {
        this._dynamicsError = 'The noise gate stopped. Reload the playground to restart audio.';
        this.pause();
      };
      this._nodes.push(gate);
      this._gate = gate;
      this._input.connect(gate);
      gate.connect(this._postGate);
      this._applyDynamics(this.dynamics);
      this._dynamicsError = null;
      return true;
    })().catch(error => {
      this._dynamicsPromise = null;
      this._dynamicsError = `The noise gate could not load. Check your connection and tap Play again. ${error.message || ''}`;
      throw new Error(this._dynamicsError);
    });
    return this._dynamicsPromise;
  }

  _applyDynamics(settings, at = this.context.currentTime) {
    const values = normalizeDynamics(settings);
    const now = this.context.currentTime;
    const apply = (parameter, value, seconds = 0.012) => {
      if (at > now) parameter.setTargetAtTime(value, at, seconds);
      else smooth(parameter, value, now, seconds);
    };
    const c = values.compressor;
    apply(this._compressor.threshold, c.threshold);
    apply(this._compressor.ratio, c.ratio);
    apply(this._compressor.attack, c.attack);
    apply(this._compressor.release, c.release);
    apply(this._compressorMakeup.gain, 10 ** (c.makeup / 20));
    apply(this._compressorWet.gain, c.enabled ? 1 : 0);
    apply(this._compressorDry.gain, c.enabled ? 0 : 1);
    if (this._gate) {
      for (const [key, value] of Object.entries(values.gate)) {
        apply(this._gate.parameters.get(key), key === 'enabled' ? Number(value) : value);
      }
    }
  }

  setDynamics(settings) {
    this.cancelQueued();
    const object = value => value && typeof value === 'object' && !Array.isArray(value) ? value : {};
    const update = object(settings);
    this.dynamics = normalizeDynamics({
      compressor: { ...this.dynamics.compressor, ...object(update.compressor) },
      gate: { ...this.dynamics.gate, ...object(update.gate) },
    });
    this.tone = null;
    if (this.context) this._applyDynamics(this.dynamics);
  }

  _makeImpulse(context) {
    const length = Math.floor(context.sampleRate * 1.8);
    const impulse = context.createBuffer(2, length, context.sampleRate);
    for (let channel = 0; channel < 2; channel++) {
      const data = impulse.getChannelData(channel);
      const random = randomGenerator(12011 + channel * 941);
      let lowpassed = 0;
      for (let index = 0; index < length; index++) {
        lowpassed = lowpassed * 0.55 + (random() * 2 - 1) * 0.45;
        data[index] = lowpassed * (1 - index / length) ** 3;
      }
    }
    return impulse;
  }

  _makeChain(context, node) {
    const drive = node(context.createGain());
    const shaper = node(context.createWaveShaper());
    shaper.curve = saturationCurve();
    shaper.oversample = '2x';
    const driveTrim = node(context.createGain());
    const linear = node(context.createGain());
    const saturated = node(context.createGain());
    const tone = node(context.createBiquadFilter());
    tone.type = 'lowpass';
    tone.Q.value = 0.55;
    const highpass = node(context.createBiquadFilter());
    highpass.type = 'highpass';
    highpass.frequency.value = 45;
    const delay = node(context.createDelay(2));
    const feedback = node(context.createGain());
    const echoTone = node(context.createBiquadFilter());
    echoTone.type = 'lowpass'; echoTone.frequency.value = 3400;
    const delayWet = node(context.createGain());
    const reverb = node(context.createConvolver());
    reverb.buffer = this._impulse;
    const reverbWet = node(context.createGain());
    const blend = node(context.createGain());
    const pathTrim = node(context.createGain());
    pathTrim.gain.value = 0.82;
    this._effectsInput.connect(linear);
    this._effectsInput.connect(drive);
    drive.connect(shaper); shaper.connect(driveTrim); driveTrim.connect(saturated);
    linear.connect(highpass); saturated.connect(highpass); highpass.connect(tone);
    tone.connect(pathTrim);
    tone.connect(delay); delay.connect(echoTone); echoTone.connect(feedback); feedback.connect(delay);
    echoTone.connect(delayWet); delayWet.connect(pathTrim);
    tone.connect(reverb); reverb.connect(reverbWet); reverbWet.connect(pathTrim);
    pathTrim.connect(blend); blend.connect(this._wetGain);
    return { drive, driveTrim, linear, saturated, tone, delay, feedback, delayWet, reverbWet, blend, pathTrim };
  }

  _applyPreset(chain, id, at = this.context.currentTime) {
    const preset = presetById(id);
    const now = this.context.currentTime;
    const distortionMix = Math.min(1, preset.drive * 3.4);
    const apply = (parameter, value, seconds = 0.025) => {
      if (at > now) parameter.setTargetAtTime(value, at, seconds);
      else smooth(parameter, value, now, seconds);
    };
    apply(chain.drive.gain, 1 + preset.drive * 13);
    apply(chain.driveTrim.gain, 0.60 / Math.sqrt(1 + preset.drive * 3));
    apply(chain.linear.gain, 1 - distortionMix);
    apply(chain.saturated.gain, distortionMix);
    apply(chain.tone.frequency, preset.tone);
    apply(chain.delayWet.gain, preset.delay);
    apply(chain.feedback.gain, Math.min(0.6, preset.feedback));
    apply(chain.reverbWet.gain, preset.reverb);
    apply(chain.delay.delayTime, this._delaySeconds(), 0.06);
    // Keep the sum of dry and returning wet signal within useful headroom.
    apply(chain.pathTrim.gain, 0.82 / (1 + preset.delay * 0.5 + preset.reverb * 0.3));
  }

  _applyBypass(bypass, at = this.context.currentTime) {
    const now = this.context.currentTime;
    const wet = this._wetGain.gain, dry = this._dryGain.gain;
    if (at > now) {
      wet.setValueAtTime(this.bypass ? 0 : 1, at);
      dry.setValueAtTime(this.bypass ? 1 : 0, at);
    } else {
      hold(wet, now); hold(dry, now);
    }
    // A short exact ramp avoids clicks and reaches zero, fully suppressing tails.
    wet.linearRampToValueAtTime(bypass ? 0 : 1, at + 0.012);
    dry.linearRampToValueAtTime(bypass ? 1 : 0, at + 0.012);
  }

  _delaySeconds() { return this.bpm ? 60 / this.bpm * 0.75 : 0.31; }

  _downbeatOffset() {
    const anchor = this.source.beatAnchor || { time: 0, beat: 0 };
    return this.bpm ? anchor.time - anchor.beat * 60 / this.bpm : 0;
  }

  _ensureBuffer() {
    if (!this._buffer && this.source.kind === 'demo') {
      this._buffer = this.context.createBuffer(2, this._demo.channels[0].length, this._demo.sampleRate);
      this._demo.channels.forEach((channel, index) => this._buffer.copyToChannel(channel, index));
    }
  }

  _invalidateSourceLoad() {
    ++this._loadGeneration;
    this._sourceAbort?.abort();
    this._sourceAbort = null;
    this._sourceLoad = null;
    this._loadingSource = false;
    this._sourceError = null;
  }

  useRecording(recording) {
    if (this._disposed) throw new Error('This audio session has closed. Reload the playground to start again.');
    if (!recording || typeof recording.url !== 'string' || !recording.url || typeof recording.title !== 'string') throw new Error('Choose a recording from the riff collection.');
    const base = new URL(import.meta.url);
    const url = new URL(recording.url, base);
    if (url.origin !== base.origin || url.protocol !== base.protocol || url.username || url.password) throw new Error('Riff recordings must come from this site.');
    const duration = Number(recording.duration);
    if (!Number.isFinite(duration) || duration <= 0 || duration > MAX_FILE_SECONDS) throw new Error('This recording needs a valid duration of up to two minutes.');
    const waveform = recording.waveform;
    if ((!Array.isArray(waveform) && !ArrayBuffer.isView(waveform)) || waveform.length !== 160 || !Array.from(waveform).every(value => typeof value === 'number' && Number.isFinite(value) && value >= 0)) throw new Error('This recording needs its preview waveform.');
    const anchor = recording.beatAnchor || { time: 0, beat: 0 };
    if (typeof anchor !== 'object' || !Number.isFinite(anchor.time) || anchor.time < 0 || anchor.time >= duration || !Number.isFinite(anchor.beat) || anchor.beat < 0 || anchor.beat >= this.beatsPerBar) throw new Error('This recording needs a valid beat anchor within the clip and its 4/4 bar.');
    this.pause();
    this._invalidateSourceLoad();
    const bpm = typeof recording.bpm === 'number' && Number.isFinite(recording.bpm) && recording.bpm >= 40 && recording.bpm <= 240 ? recording.bpm : null;
    this.source = {
      id: String(recording.id || url.pathname), kind: 'recording', title: recording.title,
      artist: String(recording.artist || ''), url: recording.url,
      bpm, bars: Number.isInteger(recording.bars) && recording.bars > 0 ? recording.bars : null,
      beatAnchor: { time: anchor.time, beat: anchor.beat }, tempoApproximate: recording.tempoApproximate === true,
      duration, spotifyUrl: typeof recording.spotifyUrl === 'string' ? recording.spotifyUrl : null,
    };
    this.bpm = bpm;
    this._recordingUrl = url.href;
    this._buffer = this._recordingCache.get(url.href) || null;
    this._duration = this._buffer?.duration || duration;
    this._offset = 0;
    this._waveform = Float32Array.from(waveform);
    if (this.context) {
      this._applyPreset(this._chainA, this.presetA);
      this._applyPreset(this._chainB, this.presetB);
    }
  }

  async _loadRecordingBuffer() {
    if (this.source.kind !== 'recording' || this._buffer) return true;
    if (this._sourceLoad) return this._sourceLoad;
    const generation = this._loadGeneration;
    const url = this._recordingUrl;
    const title = this.source.title;
    const context = this._ensureContext();
    const controller = new AbortController();
    this._sourceAbort = controller;
    this._loadingSource = true;
    this._sourceError = null;
    const current = () => !this._disposed && generation === this._loadGeneration && this.source.kind === 'recording' && this._recordingUrl === url;
    this._sourceLoad = (async () => {
      try {
        // Install the in-flight promise before even a synchronous fetch failure.
        await Promise.resolve();
        if (!current()) return false;
        const response = await fetch(url, { signal: controller.signal, credentials: 'same-origin', mode: 'same-origin' });
        if (!current()) return false;
        if (!response.ok) throw new Error(`The audio request returned ${response.status}.`);
        const announcedSize = Number(response.headers?.get('content-length'));
        if (Number.isFinite(announcedSize) && announcedSize > MAX_FILE_BYTES) throw new Error('The recording is larger than the 30 MB playback limit.');
        const bytes = await response.arrayBuffer();
        if (!current()) return false;
        if (!bytes.byteLength || bytes.byteLength > MAX_FILE_BYTES) throw new Error('The recording is empty or larger than the 30 MB playback limit.');
        const buffer = await context.decodeAudioData(bytes);
        if (!current()) return false;
        if (!buffer.duration || buffer.duration > MAX_FILE_SECONDS) throw new Error('The recording must be no longer than two minutes.');
        this._buffer = buffer;
        this._duration = buffer.duration;
        this.source = { ...this.source, duration: buffer.duration };
        this._recordingCache.set(url, buffer);
        if (this._recordingCache.size > 3) this._recordingCache.delete(this._recordingCache.keys().next().value);
        return true;
      } catch (error) {
        if (!current() || error.name === 'AbortError') return false;
        this._sourceError = `${title} could not load. Check your connection and tap Play to retry. ${error.message || ''}`;
        throw new Error(this._sourceError);
      } finally {
        if (current()) {
          this._loadingSource = false;
          this._sourceLoad = null;
          this._sourceAbort = null;
        }
      }
    })();
    return this._sourceLoad;
  }

  async play() {
    // The context and resume request happen before any await, preserving user activation.
    const context = this._ensureContext();
    const generation = ++this._playGeneration;
    const unlock = context.state !== 'running' ? context.resume() : Promise.resolve();
    await Promise.all([unlock, this._prepareDynamics(), this._loadRecordingBuffer()]);
    if (this._disposed || generation !== this._playGeneration) return false;
    if (this._dynamicsError) throw new Error(this._dynamicsError);
    if (context.state !== 'running') throw new Error('Audio is paused by your browser. Tap Play again to enable sound.');
    if (this.playing) return true;
    this._ensureBuffer();
    if (!this._buffer) throw new Error('Choose a playable audio file or return to the demo riff.');
    const now = context.currentTime;
    const source = context.createBufferSource();
    const gate = context.createGain();
    source.buffer = this._buffer;
    source.loop = true;
    source.loopStart = 0;
    source.loopEnd = this._buffer.duration;
    gate.gain.setValueAtTime(0, now);
    gate.gain.linearRampToValueAtTime(1, now + 0.018);
    source.connect(gate); gate.connect(this._input);
    source.onended = () => { source.disconnect(); gate.disconnect(); };
    this._offset %= this._buffer.duration;
    this._origin = now - this._offset;
    source.start(now, this._offset);
    this._node = { source, gate };
    this.playing = true;
    smooth(this._transport.gain, 1, now, 0.012);
    return true;
  }

  _position() {
    if (!this.playing || !this.context) return this._offset;
    return ((this.context.currentTime - this._origin) % this._duration + this._duration) % this._duration;
  }

  pause() {
    ++this._playGeneration;
    this.cancelQueued();
    if (!this.context) return;
    const now = this.context.currentTime;
    if (this.playing) this._offset = this._position();
    this.playing = false;
    if (this._node) {
      const { source, gate } = this._node;
      hold(gate.gain, now);
      gate.gain.linearRampToValueAtTime(0, now + 0.02);
      try { source.stop(now + 0.022); } catch { /* An already-ended source needs no further cleanup. */ }
      this._node = null;
    }
    smooth(this._transport.gain, 0, now, 0.008);
    this._level = 0;
  }

  async loadFile(file) {
    if (!file || typeof file.arrayBuffer !== 'function') throw new Error('Choose an audio file from your device.');
    if (file.size > MAX_FILE_BYTES) throw new Error('Choose an audio file smaller than 30 MB. A short dry guitar loop works best.');
    if (file.size === 0) throw new Error('That file is empty. Choose an audio recording.');
    this.pause();
    this._invalidateSourceLoad();
    const generation = this._loadGeneration;
    // Decoding may create a suspended context; importing never starts playback.
    const context = this._ensureContext();
    let buffer;
    try {
      buffer = await context.decodeAudioData(await file.arrayBuffer());
    } catch {
      if (generation !== this._loadGeneration || this._disposed) return false;
      throw new Error('This browser could not read that audio. Try a WAV, MP3, or M4A file.');
    }
    if (generation !== this._loadGeneration || this._disposed) return false;
    if (!buffer.duration || buffer.duration > MAX_FILE_SECONDS) throw new Error('Use a loop up to two minutes long. Trim the stem and try again.');
    this.pause();
    this._buffer = buffer;
    this._recordingUrl = null;
    this._duration = buffer.duration;
    this._offset = 0;
    this.bpm = null;
    this.source = { id: 'local-file', title: file.name || 'Your audio', artist: 'Local audio · stays on this device', kind: 'local', bpm: null, bars: null, beatAnchor: { time: 0, beat: 0 }, tempoApproximate: false, spotifyUrl: null };
    this._waveform = makeWaveform(Array.from({ length: Math.min(2, buffer.numberOfChannels) }, (_, index) => buffer.getChannelData(index)));
    this._applyPreset(this._chainA, this.presetA);
    this._applyPreset(this._chainB, this.presetB);
    return true;
  }

  useDemo() {
    this._invalidateSourceLoad();
    this.pause();
    this._recordingUrl = null;
    this.source = demoMetadata();
    this.bpm = DEMO_BPM;
    this._buffer = null;
    this._duration = this._demo.duration;
    this._offset = 0;
    this._waveform = makeWaveform(this._demo.channels);
    if (this.context) {
      this._ensureBuffer();
      this._applyPreset(this._chainA, this.presetA);
      this._applyPreset(this._chainB, this.presetB);
    }
  }

  _settleQueue() {
    if (this._queued && this.context && this.context.currentTime >= this._queued.at) {
      this.morph = this._queued.morph;
      if (this._queued.kind === 'tone') {
        this.presetA = this._queued.tone.presetA;
        this.presetB = this._queued.tone.presetB;
        this.bypass = false;
        this.dynamics = normalizeDynamics(this._queued.tone.dynamics);
        this.tone = { ...this._queued.tone, dynamics: normalizeDynamics(this._queued.tone.dynamics) };
      } else this.tone = null;
      this._queued = null;
    }
  }

  cancelQueued() {
    this._settleQueue();
    if (!this._queued) return;
    const hadTone = this._queued.kind === 'tone';
    this._queued = null;
    if (this.context) {
      const now = this.context.currentTime;
      if (hadTone) {
        // Restore every currently audible parameter; no future pair or bypass
        // event from the canceled slot may survive a fist/stop/manual change.
        this._applyPreset(this._chainA, this.presetA);
        this._applyPreset(this._chainB, this.presetB);
        this._applyDynamics(this.dynamics);
        this._applyBypass(this.bypass);
      }
      const [a, b] = mixGains(this.morph);
      smooth(this._chainA.blend.gain, a, now, 0.012);
      smooth(this._chainB.blend.gain, b, now, 0.012);
    }
  }

  setQuantize(enabled) {
    this._settleQueue();
    this.quantize = enabled === true;
    if (this.quantize || !this._queued) return;
    // Turning bar sync off honors the user's pending selection now, rather than
    // dropping it or leaving scheduled automation that could fire afterward.
    const pending = this._queued;
    this.cancelQueued();
    if (pending.kind === 'tone') this.queueTone(pending.tone);
    else this.setMorph(pending.morph);
  }

  setMorph(value) {
    this.cancelQueued();
    this.morph = clamp(value);
    this.tone = null;
    if (this.context) {
      const now = this.context.currentTime;
      const [a, b] = mixGains(this.morph);
      smooth(this._chainA.blend.gain, a, now, 0.018);
      smooth(this._chainB.blend.gain, b, now, 0.018);
    }
  }

  queueMorph(value) {
    const morph = clamp(value);
    this.cancelQueued();
    if (!this.quantize || !this.context || !this.playing || !this.bpm) {
      this.setMorph(morph);
      return null;
    }
    if (Math.abs(this.morph - morph) < 0.001) return null;
    const now = this.context.currentTime;
    const at = nextLoopBarTime(now, this._origin, this.bpm, this._duration, this.beatsPerBar, 0.065, this._downbeatOffset());
    if (at <= now) { this.setMorph(morph); return null; }
    const [a, b] = mixGains(morph);
    // These events run on the audio clock, even if rendering is delayed.
    this._chainA.blend.gain.setTargetAtTime(a, at, 0.012);
    this._chainB.blend.gain.setTargetAtTime(b, at, 0.012);
    this._queued = { kind: 'morph', morph, at };
    return { kind: 'morph', morph, at, countdown: at - now };
  }

  queueTone(value) {
    if (!value || !presetById(value.presetA) || !presetById(value.presetB)) throw new Error('Choose a tone with two valid effect presets.');
    if (value.slot != null && (!Number.isInteger(value.slot) || value.slot < 1 || value.slot > 5)) throw new Error('Choose gesture slot 1 through 5.');
    if (!Number.isFinite(value.morph)) throw new Error('This tone needs a valid A/B blend.');
    const tone = {
      id: String(value.id || `${value.presetA}-${value.presetB}`),
      name: String(value.name || 'Custom tone'),
      slot: value.slot ?? null,
      presetA: value.presetA, presetB: value.presetB, morph: clamp(value.morph),
      dynamics: normalizeDynamics(value.dynamics),
    };
    this.cancelQueued();
    const applyImmediately = () => {
      this.setPair(tone.presetA, tone.presetB);
      this.setMorph(tone.morph);
      this.setDynamics(tone.dynamics);
      this.setBypass(false);
      this.tone = tone;
      return null;
    };
    if (!this.quantize || !this.context || !this.playing || !this.bpm) return applyImmediately();
    const now = this.context.currentTime;
    const at = nextLoopBarTime(now, this._origin, this.bpm, this._duration, this.beatsPerBar, 0.065, this._downbeatOffset());
    if (at <= now) return applyImmediately();
    this._applyPreset(this._chainA, tone.presetA, at);
    this._applyPreset(this._chainB, tone.presetB, at);
    this._applyDynamics(tone.dynamics, at);
    const [a, b] = mixGains(tone.morph);
    this._chainA.blend.gain.setTargetAtTime(a, at, 0.012);
    this._chainB.blend.gain.setTargetAtTime(b, at, 0.012);
    this._applyBypass(false, at);
    this._queued = { kind: 'tone', tone, morph: tone.morph, at };
    return { ...this._queued, tone: { ...tone, dynamics: normalizeDynamics(tone.dynamics) }, countdown: at - now };
  }

  setPair(aId, bId) {
    if (!presetById(aId) || !presetById(bId)) throw new Error('Choose one of the available tone presets.');
    this.cancelQueued();
    this.presetA = aId;
    this.presetB = bId;
    this.tone = null;
    if (this.context) {
      this._applyPreset(this._chainA, aId);
      this._applyPreset(this._chainB, bId);
    }
  }

  setBypass(value) {
    this.cancelQueued();
    this.bypass = Boolean(value);
    if (this.context) this._applyBypass(this.bypass);
  }

  setVolume(value) {
    this.volume = clamp(value);
    if (this.context) smooth(this._master.gain, this.volume, this.context.currentTime, 0.018);
  }

  setTempo(value) {
    const bpm = value === null || value === '' ? null : Number(value);
    if (bpm !== null && (!Number.isFinite(bpm) || bpm < 40 || bpm > 240)) throw new Error('Enter a tempo between 40 and 240 BPM.');
    this.cancelQueued();
    this.bpm = bpm;
    this.source = { ...this.source, bpm, tempoApproximate: false };
    if (this.context) {
      const now = this.context.currentTime;
      smooth(this._chainA.delay.delayTime, this._delaySeconds(), now, 0.06);
      smooth(this._chainB.delay.delayTime, this._delaySeconds(), now, 0.06);
    }
  }

  getState() {
    this._settleQueue();
    // Browsers can suspend audio on interruptions independently of UI state.
    const running = this.playing && this.context?.state === 'running';
    if (running && this._analyser) {
      this._analyser.getFloatTimeDomainData(this._meterData);
      let energy = 0;
      for (const value of this._meterData) energy += value * value;
      const rms = Math.sqrt(energy / this._meterData.length);
      this._level = Math.min(1, rms * 5.5) * 0.6 + this._level * 0.4;
    } else this._level *= 0.78;
    const currentTime = this._position();
    const anchor = this.source.beatAnchor || { time: 0, beat: 0 };
    const beatPosition = this.bpm ? (currentTime - anchor.time) * this.bpm / 60 + anchor.beat : 0;
    const wholeBeat = Math.floor(beatPosition + 1e-9);
    return {
      playing: Boolean(running), morph: this.morph, presetA: this.presetA, presetB: this.presetB,
      bypass: this.bypass, quantize: this.quantize, volume: this.volume, bpm: this.bpm, beatsPerBar: this.beatsPerBar,
      beat: this.bpm ? ((wholeBeat % this.beatsPerBar) + this.beatsPerBar) % this.beatsPerBar + 1 : 0,
      bar: this.bpm ? Math.floor((beatPosition + 1e-9) / this.beatsPerBar) + 1 : 0,
      beatPosition,
      progress: this._duration ? currentTime / this._duration : 0,
      duration: this._duration, currentTime, level: this._level,
      queued: this._queued ? { ...this._queued, ...(this._queued.tone ? { tone: { ...this._queued.tone, dynamics: normalizeDynamics(this._queued.tone.dynamics) } } : {}), countdown: Math.max(0, this._queued.at - this.context.currentTime) } : null,
      tone: this.tone ? { ...this.tone, dynamics: normalizeDynamics(this.tone.dynamics) } : null,
      dynamics: normalizeDynamics(this.dynamics),
      dynamicsError: this._dynamicsError,
      compressionReduction: this._compressor?.reduction || 0,
      loadingSource: this._loadingSource,
      sourceError: this._sourceError,
      source: { ...this.source, beatAnchor: { ...anchor } },
    };
  }

  getWaveform() { return this._waveform; }

  dispose() {
    if (this._disposed) return;
    this._invalidateSourceLoad();
    this.pause();
    this._disposed = true;
    for (const node of this._nodes) { try { node.disconnect(); } catch { /* Already disconnected. */ } }
    this._nodes = [];
    if (this.context && this.context.state !== 'closed') this.context.close().catch(() => {});
    this._buffer = null;
    this._recordingCache.clear();
  }
}
