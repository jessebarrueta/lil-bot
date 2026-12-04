import { PRESETS, effectDefaults, normalizeEffects } from './effects.js';

const $ = id => document.getElementById(id);
const text = (node, value) => { if (node.textContent !== String(value)) node.textContent = value; };
const percent = value => `${Math.round(value * 100)}%`;
const frequency = value => value >= 1000 ? `${Number((value / 1000).toFixed(2))} kHz` : `${Math.round(value)} Hz`;

// A non-modal drawer keeps the amp, transport, and A/B controls within reach.
export function createEffectEditor({ getState, onChange, onModel, onReset, onMorph, onPlay, onSave, onOrder }) {
  const drawer = $('effect-editor');
  let side = 'a';
  let opener = null;
  let lastSignature = '';
  const openers = [...document.querySelectorAll('[data-edit-tone]')];
  const sides = [...drawer.querySelectorAll('[data-editor-side]')];
  const inputs = [...drawer.querySelectorAll('[data-effect]')];
  const choices = [...drawer.querySelectorAll('[data-effect-choice]')];
  const knobs = [...drawer.querySelectorAll('[data-knob]')];
  const model = state => side === 'a' ? state.presetA : state.presetB;
  const values = state => normalizeEffects(state.effects, state.presetA, state.presetB)[side];

  $('editor-model').replaceChildren(...PRESETS.map(preset => {
    const option = document.createElement('option');
    option.value = preset.id; option.textContent = preset.name;
    return option;
  }));

  function sync(state = getState()) {
    if (drawer.hidden) return;
    const effect = values(state);
    const signature = JSON.stringify([side, model(state), effect, state.morph, state.bpm, state.bypass]);
    if (signature !== lastSignature) {
      lastSignature = signature;
      text($('editor-title'), `Shape Tone ${side.toUpperCase()}`);
      $('editor-model').value = model(state);
      sides.forEach(button => button.setAttribute('aria-pressed', String(button.dataset.editorSide === side)));
      openers.forEach(button => button.setAttribute('aria-expanded', String(button.dataset.editTone === side)));
      for (const knob of knobs) {
        const value = Math.round(effect[knob.dataset.knob] * 100);
        knob.style.setProperty('--angle', `${-135 + 270 * value / Number(knob.dataset.max)}deg`);
        knob.setAttribute('aria-valuenow', String(value));
        knob.setAttribute('aria-valuetext', `${value} percent`);
        text($(`${knob.dataset.knob}-amount`), `${value}%`);
      }
      for (const input of inputs) {
        const key = input.dataset.effect;
        input.value = effect[key] * Number(input.dataset.scale || 1);
        const label = ['tone', 'synthCutoff'].includes(key) ? frequency(effect[key])
          : ['delayTime', 'synthAttack', 'synthRelease', 'synthGlide'].includes(key) ? `${Math.round(effect[key] * 1000)} ms`
          : key === 'synthResonance' ? `${effect[key].toFixed(1)} Q`
          : ['synthDetune', 'pitchCents'].includes(key) ? `${effect[key] > 0 ? '+' : ''}${Math.round(effect[key])} cents`
          : key === 'pitchSemitones' ? `${effect[key] > 0 ? '+' : ''}${effect[key]} st`
          : key === 'synthOscMix' ? `${Math.round((1 - effect[key]) * 100)} / ${Math.round(effect[key] * 100)}`
          : key === 'synthMix' ? `${percent(effect[key])} synth`
          : key === 'pitchMix' ? `${percent(effect[key])} shifted` : percent(effect[key]);
        text($(`${input.id}-value`), label);
        input.setAttribute('aria-valuetext', key === 'synthOscMix' ? `${Math.round((1 - effect[key]) * 100)} percent oscillator 1, ${Math.round(effect[key] * 100)} percent oscillator 2` : label);
      }
      choices.forEach(input => { input.value = effect[input.dataset.effectChoice]; });
      $('pitch-enabled').setAttribute('aria-checked', String(effect.pitchEnabled));
      text($('pitch-enabled').querySelector('span'), effect.pitchEnabled ? 'On' : 'Off');
      $('pitch-controls').hidden = !effect.pitchEnabled;
      const pitchInterval = ({ '-24': 'Two octaves down.', '-12': 'One octave down.', 0: 'Original pitch, plus any fine tuning.', 12: 'One octave up.' })[effect.pitchSemitones];
      text($('pitch-interval'), pitchInterval || `${Math.abs(effect.pitchSemitones)} semitones ${effect.pitchSemitones < 0 ? 'down' : 'up'}.`);
      $('synth-enabled').setAttribute('aria-checked', String(effect.synthEnabled));
      text($('synth-enabled').querySelector('span'), effect.synthEnabled ? 'On' : 'Off');
      $('synth-controls').hidden = !effect.synthEnabled;
      $('delay-sync').setAttribute('aria-checked', String(effect.delaySync));
      text($('delay-sync').querySelector('span'), effect.delaySync ? 'On' : 'Off');
      $('delay-beats').value = effect.delayBeats;
      $('delay-beat-control').hidden = !effect.delaySync;
      $('delay-time-control').hidden = effect.delaySync && Boolean(state.bpm);
      const milliseconds = Math.round((effect.delaySync && state.bpm ? 60 / state.bpm * effect.delayBeats : effect.delayTime) * 1000);
      text($('delay-time-help'), effect.delaySync && state.bpm ? `${milliseconds} ms at ${state.bpm} BPM. This controls echo spacing.` : effect.delaySync ? 'No BPM set. Manual time is used until you add a tempo in Loop.' : `${milliseconds} ms between echoes. Free from the tempo grid.`);
      const blend = Math.round(state.morph * 100);
      $('editor-morph').value = blend;
      text($('editor-morph-value'), `${100 - blend} A / ${blend} B`);
      $('editor-morph').setAttribute('aria-valuetext', `${100 - blend} percent Tone A, ${blend} percent Tone B`);
      const contribution = side === 'a' ? 100 - blend : blend;
      text($('editor-audition'), state.bypass ? 'Clean comparison is on. Moving a control brings the effects back.' : contribution === 0 ? `Tone ${side.toUpperCase()} is out of the mix. Tap Hear ${side.toUpperCase()} to audition your edits.` : `Tone ${side.toUpperCase()} makes up ${contribution}% of the blend.`);
    }
    text($('editor-play'), state.loadingSource ? 'Loading…' : state.playing ? 'Pause riff' : 'Play riff');
    $('editor-play').disabled = state.loadingSource || $('play-toggle').disabled;
  }

  function open(nextSide, trigger) {
    side = nextSide === 'b' ? 'b' : 'a';
    if (trigger) opener = trigger;
    drawer.hidden = false;
    lastSignature = '';
    sync();
    $('close-editor').focus({ preventScroll: true });
  }

  function close(restoreFocus = true) {
    drawer.hidden = true;
    openers.forEach(button => button.setAttribute('aria-expanded', 'false'));
    if (restoreFocus) {
      const target = opener?.isConnected && opener.getClientRects().length ? opener : document.querySelector('[data-panel][aria-selected="true"]');
      target?.focus({ preventScroll: true });
    }
  }

  openers.forEach(button => button.addEventListener('click', () => open(button.dataset.editTone, button)));
  sides.forEach(button => button.addEventListener('click', () => { side = button.dataset.editorSide; lastSignature = ''; sync(); }));
  $('close-editor').addEventListener('click', () => close());
  $('editor-model').addEventListener('change', event => onModel(side, event.target.value));
  inputs.forEach(input => input.addEventListener('input', () => onChange(side, { [input.dataset.effect]: Number(input.value) / Number(input.dataset.scale || 1) })));
  choices.forEach(input => input.addEventListener('change', () => onChange(side, { [input.dataset.effectChoice]: input.dataset.valueType === 'number' ? Number(input.value) : input.value })));
  $('synth-enabled').addEventListener('click', () => onChange(side, { synthEnabled: !values(getState()).synthEnabled }));
  $('pitch-enabled').addEventListener('click', () => onChange(side, { pitchEnabled: !values(getState()).pitchEnabled }));
  $('delay-sync').addEventListener('click', () => onChange(side, { delaySync: !values(getState()).delaySync }));
  $('delay-beats').addEventListener('change', event => onChange(side, { delayBeats: Number(event.target.value) }));
  $('editor-morph').addEventListener('input', event => onMorph(Number(event.target.value) / 100));
  drawer.querySelectorAll('[data-audition]').forEach(button => button.addEventListener('click', () => onMorph(button.dataset.audition === 'a' ? 0 : 1)));
  $('reset-effects').addEventListener('click', () => onReset(side));
  $('editor-play').addEventListener('click', onPlay);
  $('editor-save').addEventListener('click', () => { close(false); onSave(); });
  $('editor-order').addEventListener('click', () => { close(false); onOrder(); });

  for (const knob of knobs) {
    const key = knob.dataset.knob, max = Number(knob.dataset.max);
    let drag = null;
    const update = value => onChange(side, { [key]: Math.max(0, Math.min(max, Math.round(value))) / 100 });
    knob.addEventListener('pointerdown', event => {
      if (!event.isPrimary || event.button !== 0) return;
      knob.focus({ preventScroll: true });
      knob.setPointerCapture(event.pointerId);
      drag = { id: event.pointerId, y: event.clientY, x: event.clientX, value: values(getState())[key] * 100 };
      knob.classList.add('is-dragging');
      event.preventDefault();
    });
    knob.addEventListener('pointermove', event => {
      if (!drag || event.pointerId !== drag.id) return;
      update(drag.value + (drag.y - event.clientY + (event.clientX - drag.x) * 0.25) * max / (event.shiftKey ? 650 : 180));
    });
    const endDrag = () => { drag = null; knob.classList.remove('is-dragging'); };
    knob.addEventListener('pointerup', endDrag);
    knob.addEventListener('pointercancel', endDrag);
    knob.addEventListener('lostpointercapture', endDrag);
    knob.addEventListener('keydown', event => {
      const value = values(getState())[key] * 100;
      const step = event.shiftKey ? 5 : 1;
      const next = ({ ArrowUp: value + step, ArrowRight: value + step, ArrowDown: value - step, ArrowLeft: value - step, PageUp: value + 10, PageDown: value - 10, Home: 0, End: max })[event.key];
      if (next === undefined) return;
      event.preventDefault(); event.stopPropagation(); update(next);
    });
    knob.addEventListener('dblclick', () => onChange(side, { [key]: effectDefaults(model(getState()))[key] }));
  }
  drawer.addEventListener('keydown', event => {
    // Escape dismisses a native select's popup first. Keep that same key from
    // also reaching the drawer/document handlers and closing the entire editor.
    if (event.key === 'Escape' && event.target.closest?.('select')) { event.stopPropagation(); return; }
    if (event.key === 'Escape') { event.preventDefault(); event.stopPropagation(); close(); }
  });
  return { open, close, sync, get isOpen() { return !drawer.hidden; } };
}
