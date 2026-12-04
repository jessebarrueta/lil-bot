import { GuitarSynth } from './synth-dsp.js';

class AmpGuitarSynthProcessor extends AudioWorkletProcessor {
  static get parameterDescriptors() {
    return [
      { name: 'enabled', defaultValue: 0, minValue: 0, maxValue: 1, automationRate: 'a-rate' },
      { name: 'mix', defaultValue: 0.65, minValue: 0, maxValue: 1, automationRate: 'a-rate' },
      { name: 'wave', defaultValue: 0, minValue: 0, maxValue: 3, automationRate: 'k-rate' },
      { name: 'octave', defaultValue: 0, minValue: -1, maxValue: 1, automationRate: 'k-rate' },
      { name: 'wave2', defaultValue: 3, minValue: 0, maxValue: 3, automationRate: 'k-rate' },
      { name: 'octave2', defaultValue: 0, minValue: -1, maxValue: 1, automationRate: 'k-rate' },
      { name: 'detune', defaultValue: 0, minValue: -25, maxValue: 25, automationRate: 'k-rate' },
      { name: 'oscMix', defaultValue: 0.35, minValue: 0, maxValue: 1, automationRate: 'a-rate' },
      { name: 'cutoff', defaultValue: 2600, minValue: 120, maxValue: 8000, automationRate: 'k-rate' },
      { name: 'resonance', defaultValue: 0.8, minValue: 0.5, maxValue: 6, automationRate: 'k-rate' },
      { name: 'attack', defaultValue: 0.01, minValue: 0.002, maxValue: 0.4, automationRate: 'k-rate' },
      { name: 'release', defaultValue: 0.16, minValue: 0.02, maxValue: 1.2, automationRate: 'k-rate' },
      { name: 'glide', defaultValue: 0.035, minValue: 0, maxValue: 0.2, automationRate: 'k-rate' },
      // Internal routing parameters, not extra user-facing synthesizer controls.
      { name: 'trackingReference', defaultValue: 0, minValue: 0, maxValue: 1, automationRate: 'k-rate' },
      { name: 'trackingSemitones', defaultValue: 0, minValue: -25, maxValue: 13, automationRate: 'k-rate' },
    ];
  }

  constructor() {
    super();
    this.synth = new GuitarSynth(sampleRate);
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
    this.synth.process(inputs[0] || this.empty, outputs[0] || this.empty, parameters, inputs[1] || this.empty);
    return true;
  }
}

registerProcessor('amp-guitar-synth', AmpGuitarSynthProcessor);
