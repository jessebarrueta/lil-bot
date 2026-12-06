import { PitchShifter } from './pitch-dsp.js';

class AmpPitchShiftProcessor extends AudioWorkletProcessor {
  static get parameterDescriptors() {
    return [
      { name: 'enabled', defaultValue: 0, minValue: 0, maxValue: 1, automationRate: 'a-rate' },
      { name: 'semitones', defaultValue: -12, minValue: -24, maxValue: 12, automationRate: 'k-rate' },
      { name: 'cents', defaultValue: 0, minValue: -100, maxValue: 100, automationRate: 'k-rate' },
      { name: 'mix', defaultValue: 1, minValue: 0, maxValue: 1, automationRate: 'a-rate' },
      { name: 'correctionEnabled', defaultValue: 0, minValue: 0, maxValue: 1, automationRate: 'k-rate' },
      { name: 'correctionAmount', defaultValue: 1, minValue: 0, maxValue: 1, automationRate: 'k-rate' },
      { name: 'correctionSpeed', defaultValue: 0.05, minValue: 0.005, maxValue: 0.3, automationRate: 'k-rate' },
      ...Array.from({ length: 12 }, (_, note) => ({ name: `correctionNote${note}`, defaultValue: 1, minValue: 0, maxValue: 1, automationRate: 'k-rate' })),
    ];
  }

  constructor() {
    super();
    this.shifter = new PitchShifter(sampleRate);
    this.empty = [];
    this.disposed = false;
    this.port.onmessage = event => {
      if (event.data?.type !== 'dispose' || this.disposed) return;
      this.disposed = true;
      this.port.onmessage = null;
      this.port.close();
    };
  }

  process(inputs, outputs, parameters) {
    if (this.disposed) {
      for (const bus of outputs) for (const channel of bus) channel.fill(0);
      return false;
    }
    this.shifter.process(inputs[0] || this.empty, outputs[0] || this.empty, parameters);
    return true;
  }
}

registerProcessor('amp-pitch-shift', AmpPitchShiftProcessor);
