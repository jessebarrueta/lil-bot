import test, { after } from 'node:test';
import assert from 'node:assert/strict';

const registrations = new Map();
const previousGlobals = new Map(['AudioWorkletProcessor', 'registerProcessor', 'sampleRate', 'currentTime'].map(name => [name, Object.getOwnPropertyDescriptor(globalThis, name)]));

class MessagePortFixture {
  constructor() { this.onmessage = null; this.closeCount = 0; this.messages = []; }
  receive(data) { this.onmessage?.({ data }); }
  postMessage(data) { this.messages.push(structuredClone(data)); }
  close() { this.closeCount++; }
}

globalThis.AudioWorkletProcessor = class {
  constructor() { this.port = new MessagePortFixture(); }
};
globalThis.sampleRate = 48000;
globalThis.currentTime = 0;
globalThis.registerProcessor = (name, Processor) => {
  assert.equal(registrations.has(name), false, `duplicate processor ${name}`);
  registrations.set(name, Processor);
};

// The actual production entry point must load all dependencies through one
// awaited AudioWorklet addModule operation, without a registration race.
await import('../dist/amps/playground/gate-worklet.js');

after(() => {
  for (const [name, descriptor] of previousGlobals) {
    if (descriptor) Object.defineProperty(globalThis, name, descriptor);
    else delete globalThis[name];
  }
});

const expected = {
  'amp-linked-noise-gate': ['enabled', 'threshold', 'attack', 'hold', 'release'],
  'amp-pitch-shift': ['enabled', 'semitones', 'cents', 'mix', 'correctionEnabled', 'correctionAmount', 'correctionSpeed', ...Array.from({ length: 12 }, (_, note) => `correctionNote${note}`)],
  'amp-guitar-synth': ['enabled', 'mix', 'wave', 'octave', 'wave2', 'octave2', 'detune', 'oscMix', 'cutoff', 'resonance', 'attack', 'release', 'glide', 'trackingReference', 'trackingSemitones'],
};

test('the worklet entry point registers all three processors with complete, valid parameter descriptors', () => {
  assert.deepEqual([...registrations.keys()].sort(), Object.keys(expected).sort());
  for (const [name, parameterNames] of Object.entries(expected)) {
    const descriptors = registrations.get(name).parameterDescriptors;
    assert.deepEqual(descriptors.map(parameter => parameter.name).sort(), [...parameterNames].sort());
    for (const descriptor of descriptors) {
      assert.ok(Number.isFinite(descriptor.defaultValue), `${name}.${descriptor.name} default is finite`);
      assert.ok(Number.isFinite(descriptor.minValue) && Number.isFinite(descriptor.maxValue));
      assert.ok(descriptor.defaultValue >= descriptor.minValue && descriptor.defaultValue <= descriptor.maxValue);
      assert.ok(['a-rate', 'k-rate'].includes(descriptor.automationRate));
    }
  }
});

test('the synth adapter sends input1 only to the pitch detector and keeps reference audio inaudible', () => {
  const Processor = registrations.get('amp-guitar-synth');
  const processor = new Processor();
  const values = Object.fromEntries(Processor.parameterDescriptors.map(descriptor => [descriptor.name, new Float32Array([descriptor.defaultValue])]));
  values.enabled[0] = 1;
  values.mix[0] = 1;
  values.wave[0] = 3;
  values.oscMix[0] = 0;
  values.trackingReference[0] = 1;
  values.trackingSemitones[0] = -12;
  const main = new Float32Array(128), reference = new Float32Array(128), output = new Float32Array(128);
  for (let block = 0; block < 100; block++) {
    for (let frame = 0; frame < 128; frame++) reference[frame] = 0.4 * Math.sin(2 * Math.PI * 82.407 * (block * 128 + frame) / 48000);
    assert.equal(processor.process([[main], [reference]], [[output]], values), true);
    assert.ok(output.every(value => value === 0), 'a silent main input cannot sound the clean reference');
  }
  assert.ok(Math.abs(processor.synth.frequency - 82.407) < 0.3, 'the adapter forwarded reference input1 to the detector');
  assert.ok(Math.abs(processor.synth.oscillatorFrequency * processor.synth.trackingRatio - 41.2035) < 0.3);
  processor.port.receive({ type: 'dispose' });
  assert.equal(processor.process([[main], [reference]], [[output]], values), false);
});

for (const name of Object.keys(expected)) {
  test(`${name} ignores unrelated messages and permanently stops rendering after disposal`, () => {
    const Processor = registrations.get(name);
    const processor = new Processor();
    const values = Object.fromEntries(Processor.parameterDescriptors.map(descriptor => [descriptor.name, new Float32Array([descriptor.defaultValue])]));
    const left = new Float32Array(128).fill(0.2);
    const right = new Float32Array(128).fill(0.1);
    const outputs = [[new Float32Array(128), new Float32Array(128)]];

    for (const unrelated of [null, 'dispose', {}, { type: 'settings' }, { type: 'resume' }]) {
      processor.port.receive(unrelated);
      assert.equal(processor.process([[left, right]], outputs, values), true);
      assert.equal(processor.port.closeCount, 0);
      for (const channel of outputs[0]) assert.ok(channel.every(Number.isFinite));
    }
    assert.ok(outputs[0][0].some(value => value !== 0), 'normal input is processed before disposal');
    assert.equal(processor.process([], [], values), true, 'missing buses do not terminate an active processor');
    assert.equal(processor.empty.length, 0, 'absent buses share the cached empty array');

    processor.port.receive({ type: 'dispose' });
    assert.equal(processor.port.closeCount, 1);
    assert.equal(processor.port.onmessage, null);
    for (let pass = 0; pass < 3; pass++) {
      outputs[0][0].fill(0.9);
      outputs[0][1].fill(-0.9);
      processor.port.receive({ type: 'resume' });
      assert.equal(processor.process([[left, right]], outputs, values), false);
      for (const channel of outputs[0]) assert.ok(channel.every(value => value === 0), 'retired processor output is silent');
    }
    assert.equal(processor.process([], [], values), false, 'retired processors cannot restart when buses disappear');
  });
}

test('pitch telemetry is opt-in, bounded at 20 Hz, epoch-tagged, and clears with silence', () => {
  const Processor = registrations.get('amp-pitch-shift'), processor = new Processor();
  const values = Object.fromEntries(Processor.parameterDescriptors.map(p => [p.name, Float32Array.of(p.defaultValue)]));
  const input = new Float32Array(128), output = new Float32Array(128);
  let frame = 0;
  const render = (blocks, audible = true) => {
    for (let block = 0; block < blocks; block++) {
      globalThis.currentTime = frame / sampleRate;
      for (let i = 0; i < input.length; i++) input[i] = audible ? 0.3 * Math.sin(2 * Math.PI * 435 * (frame + i) / sampleRate) : 0;
      processor.process([[input]], [[output]], values);
      assert.deepEqual(output, input, 'monitoring must leave the disabled pedal exactly dry');
      frame += input.length;
    }
  };
  render(100);
  assert.equal(processor.port.messages.length, 0);
  assert.equal(processor.shifter.correction.tracking, false);
  processor.port.receive({ type: 'pitch-monitor', enabled: true, epoch: 7 });
  render(150);
  assert.equal(processor.port.messages.length, 8, '0.4 seconds produces exactly eight monitor updates');
  const reading = processor.port.messages.at(-1);
  assert.equal(reading.type, 'pitch-reading'); assert.equal(reading.epoch, 7);
  assert.ok(Math.abs(reading.frequency - 435) < 0.5); assert.equal(reading.targetNote, -1);
  assert.ok(reading.audioTime <= frame / sampleRate + 1e-9 && reading.audioTime > frame / sampleRate - 0.051);
  render(100, false);
  assert.equal(processor.port.messages.at(-1).frequency, 0);
  processor.port.receive({ type: 'pitch-monitor', enabled: false, epoch: 8 });
  const count = processor.port.messages.length;
  render(100);
  assert.equal(processor.port.messages.length, count);
  assert.equal(processor.shifter.correction.tracking, false);
  processor.port.receive({ type: 'dispose' });
  assert.equal(processor.process([[input]], [[output]], values), false);
});
