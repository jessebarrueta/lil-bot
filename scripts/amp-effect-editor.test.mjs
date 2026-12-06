import test from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { createEffectEditor } from '../dist/amps/playground/effect-editor.js';
import { AmpAudio } from '../dist/amps/playground/audio.js';
import { CORRECTION_NOTES } from '../dist/amps/playground/effects.js';
import { getSlotTone, restoreLibrary, updateSlotTone } from '../dist/amps/playground/presets.js';
import { PitchShifter } from '../dist/amps/playground/pitch-dsp.js';

const html = await readFile(new URL('../dist/amps/playground/index.html', import.meta.url), 'utf8');

// This fixture supplies only the DOM operations used by the production editor.
// It reads the real page markup and runs the real editor, sound model, and slot
// storage. It does not emulate layout, Web Audio, or browser default key actions.
class Element {
  constructor(document, tagName, attributes = {}) {
    this.ownerDocument = document;
    this.tagName = tagName.toUpperCase();
    this.attributes = new Map(); this.dataset = {}; this.children = []; this.listeners = new Map();
    this.style = { setProperty: (name, value) => { this.styles.set(name, value); } };
    this.styles = new Map(); this.className = ''; this.value = ''; this._text = '';
    this.disabled = false; this.hidden = false; this.parentElement = null;
    this.classList = { add() {}, remove() {} };
    for (const [name, value] of Object.entries(attributes)) this.setAttribute(name, value);
  }
  setAttribute(name, value) {
    this.attributes.set(name, String(value));
    if (name.startsWith('data-')) this.dataset[name.slice(5).replace(/-([a-z])/g, (_, letter) => letter.toUpperCase())] = String(value);
    if (name === 'id') this.id = String(value);
    if (name === 'class') this.className = String(value);
    if (name === 'value') this.value = String(value);
    if (name === 'disabled') this.disabled = true;
    if (name === 'hidden') this.hidden = true;
  }
  getAttribute(name) { return this.attributes.get(name) ?? null; }
  set value(value) { this._value = String(value); }
  get value() { return this._value; }
  set textContent(value) { this._text = String(value); this.children = []; }
  get textContent() { return this._text + this.children.map(child => child.textContent).join(''); }
  append(child) { child.parentElement = this; this.children.push(child); }
  replaceChildren(...children) { this.children = []; this._text = ''; children.forEach(child => this.append(child)); }
  matches(selector) {
    if (selector.startsWith('.')) return this.className.split(/\s+/).includes(selector.slice(1));
    if (/^\[[\w-]+\]$/.test(selector)) return this.attributes.has(selector.slice(1, -1));
    return this.tagName === selector.toUpperCase();
  }
  querySelectorAll(selector) {
    return this.children.flatMap(child => [...(child.matches(selector) ? [child] : []), ...child.querySelectorAll(selector)]);
  }
  querySelector(selector) { return this.querySelectorAll(selector)[0] ?? null; }
  addEventListener(type, callback) {
    if (!this.listeners.has(type)) this.listeners.set(type, []);
    this.listeners.get(type).push(callback);
  }
  dispatch(type, fields = {}) {
    const event = { target: this, currentTarget: this, ...fields, defaultPrevented: false, propagationStopped: false,
      preventDefault() { this.defaultPrevented = true; }, stopPropagation() { this.propagationStopped = true; } };
    for (const callback of this.listeners.get(type) || []) callback(event);
    return event;
  }
  click() { if (!this.disabled) this.dispatch('click'); }
  focus() { this.ownerDocument.activeElement = this; }
}

function makeDocument() {
  const elements = new Map();
  const document = { activeElement: null, createElement: tag => new Element(document, tag),
    getElementById: id => elements.get(id) ?? null };
  const root = document.createElement('document'), stack = [root];
  const voidTags = new Set(['area', 'base', 'br', 'col', 'embed', 'hr', 'img', 'input', 'link', 'meta', 'param', 'source', 'track', 'wbr']);
  for (const match of html.matchAll(/<!--[\s\S]*?-->|<![^>]*>|<\/?[a-z][^>]*>|[^<]+/gi)) {
    const token = match[0];
    if (token.startsWith('<!')) continue;
    if (token.startsWith('</')) { stack.pop(); continue; }
    if (!token.startsWith('<')) { stack.at(-1)._text += token; continue; }
    const [, tagName, source] = token.match(/^<([a-z][\w:-]*)([\s\S]*?)\/?\s*>$/i);
    const attributes = Object.fromEntries([...source.matchAll(/([\w:-]+)(?:\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s>]+)))?/g)]
      .map(([, key, double, single, plain]) => [key, double ?? single ?? plain ?? '']));
    const element = new Element(document, tagName, attributes);
    stack.at(-1).append(element);
    if (attributes.id) {
      assert.ok(!elements.has(attributes.id), `Duplicate page id: ${attributes.id}`);
      elements.set(attributes.id, element);
    }
    if (!voidTags.has(tagName.toLowerCase()) && !token.endsWith('/>')) stack.push(element);
  }
  return document;
}

function withEditor(run) {
  const previousDocument = Object.getOwnPropertyDescriptor(globalThis, 'document');
  const document = makeDocument();
  Object.defineProperty(globalThis, 'document', { value: document, configurable: true, writable: true });
  const engine = new AmpAudio();
  let library = restoreLibrary(null), slot = 0, editor;
  let monitorPlaying = false, monitorSide = null, readings = {};
  const changes = [];
  engine.queueTone(getSlotTone(library, slot));
  const change = (side, patch) => {
    changes.push({ side, patch: structuredClone(patch) });
    engine.setEffectParameters(side, patch);
    engine.setBypass(false); // Same side effect as app.js: a disabled no-op must not reach this path.
    library = updateSlotTone(library, slot, engine.getState());
    editor.sync();
  };
  try {
    editor = createEffectEditor({ getState: () => ({ ...engine.getState(), playing: monitorPlaying }), onChange: change,
      onPitchMonitor: side => { monitorSide = side; engine.setPitchMonitorSide(side); }, getPitchReading: side => readings[side],
      onModel() {}, onReset() {}, onMorph() {}, onPlay() {}, onSave() {}, onOrder() {} });
    editor.sync();
    const node = id => { const value = document.getElementById(id); assert.ok(value, `Missing production node ${id}`); return value; };
    return run({ document, engine, editor, changes, node, keys: node('correction-keyboard').children,
      monitor(next, playing = true) { readings = next; monitorPlaying = playing; editor.sync(); },
      get monitorSide() { return monitorSide; },
      recall(index) { slot = index; engine.queueTone(getSlotTone(library, slot)); editor.sync(); },
      saved(index) { return getSlotTone(library, index); } });
  } finally {
    engine.dispose();
    if (previousDocument) Object.defineProperty(globalThis, 'document', previousDocument);
    else delete globalThis.document;
  }
}

test('the production editor creates twelve named toggles and a disabled no-op reset', () => withEditor(h => {
  assert.deepEqual(h.keys.map(key => key.textContent), CORRECTION_NOTES);
  assert.equal(h.keys.filter(key => key.className.includes('white-key')).length, 7);
  assert.equal(h.keys.filter(key => key.className.includes('black-key')).length, 5);
  h.keys.forEach((key, index) => {
    assert.equal(key.type, 'button');
    assert.equal(key.getAttribute('aria-pressed'), 'true');
    assert.equal(key.getAttribute('aria-label'), CORRECTION_NOTES[index].replace('♯', ' sharp'));
    assert.match(key.title, /Exclude .* in every octave/);
  });
  assert.equal(h.node('correction-enabled').getAttribute('aria-checked'), 'false');
  assert.equal(h.node('correction-controls').hidden, true);
  assert.equal(h.node('correction-note-status').textContent, 'All 12 notes enabled.');
  assert.equal(h.node('correction-all-notes').disabled, true);
  h.engine.setBypass(true); h.editor.sync();
  h.node('correction-all-notes').click();
  assert.equal(h.changes.length, 0, 'an already-complete reset must not dispatch a sound edit');
  assert.equal(h.engine.getState().bypass, true, 'an already-complete reset must not leave Clean');
}));

test('white and black key clicks persist independently across A/B and real preset tabs', () => withEditor(h => {
  h.keys[0].click(); h.keys[1].click();
  assert.deepEqual(h.changes.map(change => change.side), ['a', 'a']);
  assert.equal(h.keys[0].getAttribute('aria-pressed'), 'false');
  assert.equal(h.keys[1].getAttribute('aria-pressed'), 'false');
  assert.match(h.node('correction-note-status').textContent, /^10 notes/);
  assert.equal(h.node('correction-all-notes').disabled, false);
  h.editor.open('b');
  assert.ok(h.keys.every(key => key.getAttribute('aria-pressed') === 'true'));
  h.keys[4].click();
  assert.equal(h.changes.at(-1).side, 'b');
  h.recall(1);
  assert.ok(h.keys.every(key => key.getAttribute('aria-pressed') === 'true'));
  h.recall(0);
  assert.equal(h.keys[4].getAttribute('aria-pressed'), 'false');
  assert.equal(h.keys[0].getAttribute('aria-pressed'), 'true');
  h.editor.open('a');
  assert.equal(h.keys[0].getAttribute('aria-pressed'), 'false');
  assert.equal(h.keys[1].getAttribute('aria-pressed'), 'false');
  assert.equal(h.keys[4].getAttribute('aria-pressed'), 'true');
  assert.ok(h.saved(1).effects.a.correctionNotes.every(Boolean));
  assert.ok(h.saved(1).effects.b.correctionNotes.every(Boolean));
  h.node('correction-all-notes').click();
  assert.equal(h.node('correction-all-notes').disabled, true);
  assert.ok(h.engine.getState().effects.a.correctionNotes.every(Boolean));
  assert.equal(h.engine.getState().effects.b.correctionNotes[4], false, 'reset A must retain B targets');
}));

test('Single selects A while retaining the hidden B note choices', () => withEditor(h => {
  h.editor.open('b'); h.keys[8].click();
  h.engine.setMode('single'); h.editor.sync(); h.editor.open('b');
  assert.equal(h.node('effect-editor').querySelector('.editor-side').hidden, true);
  h.keys[2].click();
  assert.equal(h.changes.at(-1).side, 'a');
  assert.equal(h.engine.getState().effects.b.correctionNotes[8], false);
  h.engine.setMode('blend'); h.editor.sync(); h.editor.open('b');
  assert.equal(h.node('effect-editor').querySelector('.editor-side').hidden, false);
  assert.equal(h.keys[8].getAttribute('aria-pressed'), 'false');
  assert.equal(h.keys[2].getAttribute('aria-pressed'), 'true');
}));

test('empty targets bypass correction without changing transpose, blend, or the enable choice', () => withEditor(h => {
  h.engine.setEffectParameters('a', { pitchEnabled: true, pitchSemitones: 7, pitchCents: -14, pitchMix: 0.65 });
  h.editor.sync(); h.node('correction-enabled').click();
  h.keys.forEach(key => key.click());
  const effect = h.engine.getState().effects.a;
  assert.ok(effect.correctionNotes.every(note => !note));
  assert.equal(effect.correctionEnabled, true);
  assert.deepEqual([effect.pitchEnabled, effect.pitchSemitones, effect.pitchCents, effect.pitchMix], [true, 7, -14, 0.65]);
  assert.equal(h.node('correction-note-status').textContent, 'No notes enabled. Correction is bypassed.');
  assert.equal(h.node('pitch-mix-controls').hidden, false);
  h.node('correction-all-notes').click();
  assert.ok(h.engine.getState().effects.a.correctionNotes.every(Boolean));
  h.node('correction-enabled').click();
  assert.equal(h.node('pitch-mix-controls').hidden, false, 'Transpose still needs its shared mix');
  h.node('pitch-enabled').click();
  assert.equal(h.node('pitch-mix-controls').hidden, true);
  assert.equal(h.engine.getState().effects.a.pitchMix, 0.65);
}));

test('correction controls scale their values and sync imported state without dispatching edits', () => withEditor(h => {
  h.node('correction-enabled').click();
  const amount = h.node('effect-correctionAmount'), speed = h.node('effect-correctionSpeed');
  amount.value = '73'; amount.dispatch('input');
  speed.value = '125'; speed.dispatch('input');
  assert.equal(h.engine.getState().effects.a.correctionAmount, 0.73);
  assert.equal(h.engine.getState().effects.a.correctionSpeed, 0.125);
  assert.equal(h.node('effect-correctionAmount-value').textContent, '73%');
  assert.equal(h.node('effect-correctionSpeed-value').textContent, '125 ms');
  assert.equal(speed.getAttribute('aria-valuetext'), '125 ms');
  const imported = h.engine.getState();
  imported.effects.a.correctionNotes = Array(12).fill(false); imported.effects.a.correctionNotes[11] = true;
  imported.effects.a.correctionSpeed = 0.037; imported.effects.a.correctionAmount = 0.45;
  const before = h.changes.length;
  h.engine.queueTone(imported); h.editor.sync();
  assert.equal(h.changes.length, before, 'rendering imported state must not call the edit callback');
  assert.deepEqual(h.keys.map(key => key.getAttribute('aria-pressed')), Array.from({ length: 12 }, (_, note) => String(note === 11)));
  assert.equal(h.node('correction-note-status').textContent, '1 note enabled.');
  assert.equal(speed.value, '37');
  assert.equal(h.node('effect-correctionSpeed-value').textContent, '37 ms');
  assert.equal(h.node('effect-correctionAmount-value').textContent, '45%');
}));

test('arrow navigation wraps chromatically and leaves Space/Enter to native button activation', () => withEditor(h => {
  h.keys[0].focus();
  for (const [from, key, to] of [[0, 'ArrowRight', 1], [1, 'ArrowLeft', 0], [0, 'ArrowLeft', 11], [11, 'Home', 0], [0, 'End', 11]]) {
    const event = h.keys[from].dispatch('keydown', { key });
    assert.equal(event.defaultPrevented, true);
    assert.equal(event.propagationStopped, true);
    assert.equal(h.document.activeElement, h.keys[to]);
  }
  assert.equal(h.changes.length, 0, 'moving focus must not toggle a target');
  for (const key of [' ', 'Enter']) {
    const before = h.changes.length;
    const event = h.keys[11].dispatch('keydown', { key });
    assert.equal(event.defaultPrevented, false, `${key} must remain available to the browser button`);
    assert.equal(h.changes.length, before, 'keydown must not duplicate the native click');
    h.keys[11].click();
    assert.equal(h.changes.length, before + 1);
    assert.equal(h.document.activeElement, h.keys[11], 'sync must retain the focused key element');
  }
  const number = h.keys[11].dispatch('keydown', { key: '3', code: 'Digit3' });
  assert.equal(number.defaultPrevented, false);
  assert.equal(number.propagationStopped, false, 'number keys must bubble to existing preset shortcuts');
}));

function detectedReading(hertz, effect) {
  const shifter = new PitchShifter(48000); shifter.setMonitorEnabled(true);
  const input = new Float32Array(128), output = new Float32Array(128);
  const settings = { enabled: Number(effect.pitchEnabled), semitones: effect.pitchSemitones, cents: effect.pitchCents,
    mix: effect.pitchMix, correctionEnabled: Number(effect.correctionEnabled), correctionAmount: effect.correctionAmount,
    correctionSpeed: effect.correctionSpeed, ...Object.fromEntries(effect.correctionNotes.map((on, n) => [`correctionNote${n}`, Number(on)])) };
  for (let block = 0; block < 120; block++) {
    for (let frame = 0; frame < input.length; frame++) input[frame] = 0.3 * Math.sin(2 * Math.PI * hertz * (block * 128 + frame) / 48000);
    shifter.process([input], [output], settings);
  }
  return shifter.pitchReading();
}

test('rendered audio highlights an excluded input independently of allowed target, focus, and stored tone', () => withEditor(h => {
  h.node('correction-enabled').click();
  h.keys[9].focus();
  h.monitor({ a: detectedReading(435, h.engine.getState().effects.a) });
  assert.equal(h.node('correction-input-note').textContent, 'Input A4');
  assert.equal(h.node('correction-target-note').textContent, 'Target A4');
  assert.equal(h.keys[9].dataset.input, 'true'); assert.equal(h.keys[9].dataset.target, 'true');
  h.keys[9].click();
  assert.equal(h.keys[9].dataset.target, 'false', 'an excluded target disappears before the next audio update');
  const before = structuredClone(h.saved(0)), editCount = h.changes.length;
  h.monitor({ a: detectedReading(435, h.engine.getState().effects.a) });
  assert.equal(h.keys[9].dataset.input, 'true');
  assert.equal(h.keys[9].getAttribute('aria-pressed'), 'false');
  assert.equal(h.keys[8].dataset.target, 'true');
  assert.equal(h.node('correction-target-note').textContent, 'Target G♯4');
  assert.equal(h.document.activeElement, h.keys[9]);
  assert.equal(h.changes.length, editCount); assert.deepEqual(h.saved(0), before);
  h.monitor({});
  assert.ok(h.keys.every(key => key.dataset.input === 'false' && key.dataset.target === 'false'));
  assert.equal(h.node('correction-input-note').textContent, 'Input —');
}));

test('disabled correction still displays input and monitor follows the visible side and playback lifecycle', () => withEditor(h => {
  h.engine.setMode('blend');
  const readings = { a: detectedReading(435, h.engine.getState().effects.a), b: detectedReading(330, h.engine.getState().effects.b) };
  h.monitor(readings);
  assert.equal(h.monitorSide, 'a');
  assert.equal(h.node('correction-input-note').textContent, 'Input A4');
  assert.equal(h.node('correction-target-note').textContent, 'Target —');
  h.editor.open('b');
  assert.equal(h.monitorSide, 'b'); assert.equal(h.node('correction-input-note').textContent, 'Input E4');
  h.engine.setMode('single'); h.editor.sync();
  assert.equal(h.monitorSide, 'a'); assert.equal(h.node('correction-input-note').textContent, 'Input A4');
  h.node('panel-tone').hidden = true; h.editor.sync();
  assert.equal(h.monitorSide, null); assert.equal(h.node('correction-input-note').textContent, 'Input —');
  h.node('panel-tone').hidden = false; h.monitor(readings, false);
  assert.equal(h.monitorSide, null);
  h.monitor(readings); h.engine.setBypass(true); h.editor.sync();
  assert.equal(h.monitorSide, null);
  h.engine.setBypass(false); h.editor.sync(); h.editor.dispose();
  assert.equal(h.monitorSide, null);
  h.editor.sync(); assert.equal(h.monitorSide, null, 'disposed editor cannot restart analysis');
}));
