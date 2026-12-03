import { LinkedNoiseGate } from './gate-dsp.js';

class AmpNoiseGateProcessor extends AudioWorkletProcessor {
  static get parameterDescriptors() {
    return [
      { name: 'enabled', defaultValue: 1, minValue: 0, maxValue: 1, automationRate: 'a-rate' },
      { name: 'threshold', defaultValue: -55, minValue: -90, maxValue: -15, automationRate: 'k-rate' },
      { name: 'attack', defaultValue: 0.003, minValue: 0.001, maxValue: 0.05, automationRate: 'k-rate' },
      { name: 'hold', defaultValue: 0.08, minValue: 0, maxValue: 0.5, automationRate: 'k-rate' },
      { name: 'release', defaultValue: 0.12, minValue: 0.02, maxValue: 1, automationRate: 'k-rate' },
    ];
  }

  constructor() {
    super();
    this.gate = new LinkedNoiseGate(sampleRate);
  }

  process(inputs, outputs, parameters) {
    this.gate.process(inputs[0] || [], outputs[0] || [], parameters);
    return true;
  }
}

registerProcessor('amp-linked-noise-gate', AmpNoiseGateProcessor);
