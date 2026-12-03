import test from 'node:test';
import assert from 'node:assert/strict';
import { FACTORY_PRESETS, DEFAULT_SLOTS, restoreLibrary, serializeLibrary, sameTone } from '../dist/amps/playground/presets.js';
import { DEFAULT_DYNAMICS, normalizeDynamics } from '../dist/amps/playground/dynamics.js';
import { PRESETS, DEFAULT_ORDER, effectDefaults, normalizeEffects, normalizeOrder } from '../dist/amps/playground/effects.js';

const customTone = (overrides = {}) => ({ id: 'user-example', name: 'My tone', presetA: 'warm', presetB: 'space', morph: 0.5, factory: false, ...overrides });

test('the sound library can exceed five presets while the performance bank stays five slots', () => {
  const library = restoreLibrary(null);
  const originals = library.presets.length;
  for (let i = 0; i < 24; i++) library.presets.push({ id: `user-tone-${i}`, name: `My tone ${i}`, presetA: 'fuzz', presetB: 'space', morph: i / 24, factory: false });
  library.slots = ['user-tone-23', 'orbit', 'user-tone-0', 'warm-room', 'user-tone-12'];
  const restored = restoreLibrary(JSON.parse(JSON.stringify(serializeLibrary(library))));
  assert.equal(restored.presets.length, originals + 24);
  assert.equal(restored.slots.length, 5);
  assert.deepEqual(restored.slots, library.slots);
  assert.equal(restored.presets.find(p => p.id === 'user-tone-23').morph, 23 / 24);
});

test('corrupt or obsolete local entries cannot replace factory sounds or leave dangling slot assignments', () => {
  const library = restoreLibrary({
    custom: [
      { id: 'warm-room', name: 'Overwrite factory', presetA: 'fuzz', presetB: 'space', morph: 1 },
      { id: 'user-missing-effect', name: 'Broken', presetA: 'missing', presetB: 'space', morph: 0.5 },
      { id: 'user-bad-morph', name: 'Broken', presetA: 'fuzz', presetB: 'space', morph: 99 },
      { id: 'user-valid', name: '  Saved sound  ', presetA: 'fuzz', presetB: 'space', morph: 0.7 },
      { id: 'user-valid', name: 'Duplicate', presetA: 'warm', presetB: 'space', morph: 0.2 },
    ],
    slots: ['user-missing-effect', 'user-valid', null, 'removed', 'orbit', 'user-valid'],
  });
  assert.equal(library.presets.length, FACTORY_PRESETS.length + 1);
  assert.equal(library.presets.find(p => p.id === 'warm-room').name, 'Warm room');
  assert.equal(library.presets.find(p => p.id === 'user-valid').name, 'Saved sound');
  assert.deepEqual(library.slots, [DEFAULT_SLOTS[0], 'user-valid', DEFAULT_SLOTS[2], DEFAULT_SLOTS[3], 'orbit']);
});

test('saved tone state contains complete sound settings without audio or camera data', () => {
  const library = restoreLibrary(null);
  library.presets.push(customTone({ audioFile: 'private recording', camera: 'private frame', dynamics: { ...normalizeDynamics(), camera: 'private frame', compressor: { ...DEFAULT_DYNAMICS.compressor, audioFile: 'private recording' } } }));
  const serialized = serializeLibrary(library);
  assert.deepEqual(Object.keys(serialized.custom[0]).sort(), ['dynamics', 'effects', 'id', 'morph', 'name', 'order', 'presetA', 'presetB']);
  assert.deepEqual(serialized.custom[0].dynamics, normalizeDynamics(DEFAULT_DYNAMICS));
  assert.doesNotMatch(JSON.stringify(serialized), /private|camera|audioFile/);
  assert.equal(sameTone(serialized.custom[0], { presetA: 'warm', presetB: 'space', morph: 0.5, slot: 2 }), true);
  assert.equal(sameTone(serialized.custom[0], { presetA: 'fuzz', presetB: 'space', morph: 0.5 }), false);
  assert.equal(sameTone(serialized.custom[0], { presetA: 'warm', presetB: 'space', morph: 0.8 }), false);
});

test('legacy custom presets migrate to complete compressor and gate defaults', () => {
  const library = restoreLibrary({ custom: [customTone()], slots: ['user-example'] });
  const restored = library.presets.find(p => p.id === 'user-example');
  assert.deepEqual(restored.dynamics, normalizeDynamics(DEFAULT_DYNAMICS));
  assert.equal(library.slots[0], 'user-example');
  assert.deepEqual(library.slots.slice(1), DEFAULT_SLOTS.slice(1));
  assert.equal(sameTone(customTone(), restored), true);
  for (const p of FACTORY_PRESETS) assert.deepEqual(p.dynamics, normalizeDynamics(DEFAULT_DYNAMICS));
});

test('a saved dynamics configuration and five-slot assignment survive a JSON round trip', () => {
  const dynamics = {
    compressor: { enabled: false, threshold: -31.5, ratio: 7.2, attack: 0.018, release: 0.46, makeup: 4.5 },
    gate: { enabled: true, threshold: -64.5, attack: 0.012, hold: 0.22, release: 0.65 },
  };
  const library = restoreLibrary(null);
  library.presets.push(customTone({ dynamics }));
  library.slots = ['orbit', 'user-example', 'glass-house', 'user-example', 'soft-focus'];
  const restored = restoreLibrary(JSON.parse(JSON.stringify(serializeLibrary(library))));
  assert.deepEqual(restored.presets.find(p => p.id === 'user-example').dynamics, dynamics);
  assert.deepEqual(restored.slots, library.slots);
  assert.equal(sameTone(restored.presets.find(p => p.id === 'user-example'), customTone({ dynamics })), true);
});

test('corrupt dynamics normalize safely while corrupt effect routing remains rejected', () => {
  const dynamics = {
    compressor: { enabled: 'false', threshold: -1000, ratio: 0, attack: NaN, release: Infinity, makeup: '7' },
    gate: { enabled: false, threshold: 999, attack: -1, hold: 2, release: NaN },
  };
  const library = restoreLibrary({ custom: [customTone({ dynamics }), customTone({ id: 'user-corrupt-routing', presetA: 'missing', dynamics })] });
  const restored = library.presets.find(p => p.id === 'user-example');
  assert.deepEqual(restored.dynamics, {
    compressor: { enabled: true, threshold: -60, ratio: 1, attack: DEFAULT_DYNAMICS.compressor.attack, release: DEFAULT_DYNAMICS.compressor.release, makeup: DEFAULT_DYNAMICS.compressor.makeup },
    gate: { enabled: false, threshold: -15, attack: 0.001, hold: 0.5, release: DEFAULT_DYNAMICS.gate.release },
  });
  assert.equal(library.presets.some(p => p.id === 'user-corrupt-routing'), false);
  for (const invalid of [null, false, 'invalid', [], { compressor: null, gate: [] }]) {
    const migrated = restoreLibrary({ custom: [customTone({ dynamics: invalid })] }).presets.find(p => p.id === 'user-example');
    assert.deepEqual(migrated.dynamics, normalizeDynamics(DEFAULT_DYNAMICS));
  }
});

test('each dynamics adjustment changes tone identity without depending on a preset name or slot', () => {
  const baseline = customTone({ dynamics: normalizeDynamics() });
  const adjustments = {
    compressor: { enabled: false, threshold: -28, ratio: 5, attack: 0.021, release: 0.31, makeup: 2 },
    gate: { enabled: false, threshold: -65, attack: 0.012, hold: 0.21, release: 0.4 },
  };
  assert.equal(sameTone(baseline, { ...baseline, id: 'user-renamed', name: 'Another name', slot: 4 }), true);
  for (const [section, values] of Object.entries(adjustments)) {
    for (const [key, value] of Object.entries(values)) {
      const dynamics = normalizeDynamics(baseline.dynamics);
      dynamics[section][key] = value;
      assert.equal(sameTone(baseline, { ...baseline, dynamics }), false, `${section}.${key} must mark an edited tone unsaved`);
    }
  }
  const tinyDifference = normalizeDynamics(baseline.dynamics);
  tinyDifference.compressor.attack += 1e-8;
  assert.equal(sameTone(baseline, { ...baseline, dynamics: tinyDifference }), true);
  tinyDifference.compressor.attack += 0.0001;
  assert.equal(sameTone(baseline, { ...baseline, dynamics: tinyDifference }), false);
});

test('restored and serialized dynamics have independent mutable copies', () => {
  const savedDynamics = normalizeDynamics();
  const saved = { custom: [customTone({ dynamics: savedDynamics })] };
  const first = restoreLibrary(saved), second = restoreLibrary(saved);
  const a = first.presets.find(p => p.id === 'user-example');
  a.dynamics.gate.threshold = -68;
  first.presets[0].dynamics.compressor.threshold = -35;
  assert.equal(savedDynamics.gate.threshold, DEFAULT_DYNAMICS.gate.threshold);
  assert.equal(second.presets.find(p => p.id === 'user-example').dynamics.gate.threshold, DEFAULT_DYNAMICS.gate.threshold);
  assert.equal(FACTORY_PRESETS[0].dynamics.compressor.threshold, DEFAULT_DYNAMICS.compressor.threshold);
  const serialized = serializeLibrary(first);
  serialized.custom[0].dynamics.gate.threshold = -72;
  assert.equal(a.dynamics.gate.threshold, -68);
});

test('serialization rejects malformed custom tones and repairs stale slot IDs before writing', () => {
  const serialized = serializeLibrary({
    presets: [null, customTone(), customTone({ id: 'user-invalid', morph: Infinity })],
    slots: ['user-invalid', 'user-example', 'missing', null, 'orbit', 'user-example'],
  });
  assert.equal(serialized.custom.length, 1);
  assert.deepEqual(serialized.slots, [DEFAULT_SLOTS[0], 'user-example', DEFAULT_SLOTS[2], DEFAULT_SLOTS[3], 'orbit']);
  assert.deepEqual(serializeLibrary(null), { custom: [], slots: [...DEFAULT_SLOTS] });
});

test('legacy tones inherit complete effect settings from each selected model and a safe serial order', () => {
  const legacy = customTone({ presetA: 'fuzz', presetB: 'clean' });
  const restored = restoreLibrary({ custom: [legacy] }).presets.find(p => p.id === legacy.id);
  assert.deepEqual(restored.effects.a, {
    drive: 0.86, tone: 2700, delay: 0.07, feedback: 0.16, reverb: 0.10,
    delayTime: 0.31, delaySync: true, delayBeats: 0.75,
  });
  assert.deepEqual(restored.effects.b, {
    drive: 0, tone: 8800, delay: 0, feedback: 0, reverb: 0.06,
    delayTime: 0.31, delaySync: true, delayBeats: 0.75,
  });
  assert.deepEqual(restored.order, ['gate', 'compressor', 'drive', 'filter', 'delay', 'reverb']);
  assert.equal(sameTone(legacy, restored), true);
  for (const preset of FACTORY_PRESETS) {
    assert.deepEqual(preset.effects.a, effectDefaults(preset.presetA));
    assert.deepEqual(preset.effects.b, effectDefaults(preset.presetB));
    assert.deepEqual(preset.order, DEFAULT_ORDER);
    assert.equal(Object.isFrozen(preset.effects), true);
    assert.equal(Object.isFrozen(preset.effects.a), true);
    assert.equal(Object.isFrozen(preset.effects.b), true);
    assert.equal(Object.isFrozen(preset.order), true);
  }
});

test('effect controls clamp finite values, reject invalid scalar types, and discard unknown fields', () => {
  const effects = normalizeEffects({
    a: { drive: 99, tone: -1, delay: 2, feedback: 1, reverb: -4, delayTime: 8, delaySync: false, delayBeats: 2, camera: 'private frame' },
    b: { drive: NaN, tone: Infinity, delay: '0.5', feedback: -2, reverb: NaN, delayTime: -5, delaySync: 'false', delayBeats: 0.123, arbitrary: 'ignored' },
    audioFile: 'private recording',
  }, 'clean', 'space');
  assert.deepEqual(effects.a, { drive: 1, tone: 200, delay: 0.8, feedback: 0.8, reverb: 0, delayTime: 1.5, delaySync: false, delayBeats: 2 });
  assert.deepEqual(effects.b, { drive: 0.08, tone: 6700, delay: 0.39, feedback: 0, reverb: 0.4, delayTime: 0.04, delaySync: true, delayBeats: 0.75 });
  assert.doesNotMatch(JSON.stringify(effects), /private|arbitrary|camera|audioFile/);
  for (const invalid of [null, false, [], 'invalid', { a: [], b: null }]) {
    assert.deepEqual(normalizeEffects(invalid, 'fuzz', 'clean'), { a: effectDefaults('fuzz'), b: effectDefaults('clean') });
  }
  const upperTone = normalizeEffects({ a: { tone: 99999, drive: -1, delay: -1, feedback: 99, reverb: 99 } });
  assert.equal(upperTone.a.tone, 12000);
  assert.equal(upperTone.a.drive, 0);
  assert.equal(upperTone.a.delay, 0);
  assert.equal(upperTone.a.feedback, 0.8);
  assert.equal(upperTone.a.reverb, 0.8);
});

test('effect order accepts complete permutations and rejects missing, duplicate, foreign, and sparse stages', () => {
  const creativeOrder = ['drive', 'filter', 'delay', 'reverb', 'compressor', 'gate'];
  const valid = normalizeOrder(creativeOrder);
  assert.deepEqual(valid, creativeOrder);
  assert.notEqual(valid, creativeOrder);
  const sparse = [...DEFAULT_ORDER];
  delete sparse[1];
  for (const invalid of [null, false, 'gate', [], ['gate'], [...DEFAULT_ORDER, 'gate'], ['gate', 'gate', 'drive', 'filter', 'delay', 'reverb'], ['gate', 'compressor', 'drive', 'filter', 'delay', 'output'], sparse]) {
    assert.deepEqual(normalizeOrder(invalid), DEFAULT_ORDER);
  }
  valid[0] = 'invalid';
  assert.equal(creativeOrder[0], 'drive');
  const defaults = normalizeOrder();
  defaults.reverse();
  assert.deepEqual(DEFAULT_ORDER, ['gate', 'compressor', 'drive', 'filter', 'delay', 'reverb']);
});

test('custom effect amounts, delay timing, and creative gate placement survive a saved preset round trip', () => {
  const effects = {
    a: { drive: 0.73, tone: 1450, delay: 0.56, feedback: 0.62, reverb: 0.49, delayTime: 0.23, delaySync: false, delayBeats: 0.5 },
    b: { drive: 0.11, tone: 11200, delay: 0.63, feedback: 0.7, reverb: 0.68, delayTime: 1.17, delaySync: true, delayBeats: 1.5 },
  };
  const order = ['compressor', 'drive', 'filter', 'delay', 'reverb', 'gate'];
  const library = restoreLibrary(null);
  library.presets.push(customTone({ effects, order, quantize: true, camera: 'private frame' }));
  library.slots = ['user-example', 'orbit', 'user-example', 'warm-room', 'soft-focus'];
  const saved = serializeLibrary(library);
  const restored = restoreLibrary(JSON.parse(JSON.stringify(saved)));
  const tone = restored.presets.find(p => p.id === 'user-example');
  assert.deepEqual(tone.effects, effects);
  assert.deepEqual(tone.order, order);
  assert.deepEqual(restored.slots, library.slots);
  assert.equal(sameTone(tone, customTone({ effects, order })), true);
  assert.doesNotMatch(JSON.stringify(saved), /private|camera|quantize/);
});

test('editing any effect setting or stage order changes tone identity', () => {
  const baseline = customTone({ effects: normalizeEffects(), order: normalizeOrder() });
  const adjustments = { drive: 0.56, tone: 1234, delay: 0.66, feedback: 0.72, reverb: 0.61, delayTime: 0.123, delaySync: false, delayBeats: 1.5 };
  for (const side of ['a', 'b']) {
    for (const [key, value] of Object.entries(adjustments)) {
      const effects = normalizeEffects(baseline.effects);
      effects[side][key] = value;
      assert.equal(sameTone(baseline, { ...baseline, effects }), false, `${side}.${key} must mark an edited tone unsaved`);
    }
  }
  const order = [...baseline.order];
  [order[0], order[1]] = [order[1], order[0]];
  assert.equal(sameTone(baseline, { ...baseline, order }), false);
  const tinyDifference = normalizeEffects(baseline.effects);
  tinyDifference.a.delayTime += 1e-8;
  assert.equal(sameTone(baseline, { ...baseline, effects: tinyDifference }), true);
});

test('normalized, restored, and serialized effect settings and order never alias their inputs or factory data', () => {
  const effects = normalizeEffects(null, 'fuzz', 'space'), order = normalizeOrder();
  const saved = { custom: [customTone({ presetA: 'fuzz', effects, order })] };
  const first = restoreLibrary(saved), second = restoreLibrary(saved);
  const a = first.presets.find(p => p.id === 'user-example');
  a.effects.a.drive = 0.1;
  a.effects.b.reverb = 0.77;
  a.order.reverse();
  assert.equal(effects.a.drive, 0.86);
  assert.equal(effects.b.reverb, 0.4);
  assert.deepEqual(order, DEFAULT_ORDER);
  assert.deepEqual(second.presets.find(p => p.id === 'user-example').effects, effects);
  assert.deepEqual(second.presets.find(p => p.id === 'user-example').order, order);
  first.presets[0].effects.a.drive = 0.92;
  first.presets[0].order.reverse();
  assert.equal(FACTORY_PRESETS[0].effects.a.drive, 0.24);
  assert.deepEqual(FACTORY_PRESETS[0].order, DEFAULT_ORDER);
  const serialized = serializeLibrary(first);
  serialized.custom[0].effects.a.drive = 0.25;
  serialized.custom[0].order.reverse();
  assert.equal(a.effects.a.drive, 0.1);
  assert.notDeepEqual(a.order, serialized.custom[0].order);
  const model = PRESETS.find(p => p.id === 'fuzz');
  assert.equal(Object.isFrozen(model), true);
  const defaults = effectDefaults('fuzz');
  defaults.drive = 0;
  assert.equal(effectDefaults('fuzz').drive, 0.86);
  assert.equal(normalizeEffects({ a: defaults }, 'fuzz', 'fuzz').b.drive, 0.86);
});

test('corrupt stored effect order resets safely while the rest of the saved tone remains usable', () => {
  const library = restoreLibrary({ custom: [customTone({
    effects: { a: { feedback: 999, delay: -1 }, b: { drive: 'invalid' } },
    order: ['gate', 'compressor', 'delay', 'delay', 'reverb', 'drive'],
  })], slots: ['user-example'] });
  const tone = library.presets.find(p => p.id === 'user-example');
  assert.equal(tone.effects.a.feedback, 0.8);
  assert.equal(tone.effects.a.delay, 0);
  assert.equal(tone.effects.b.drive, 0.08);
  assert.deepEqual(tone.order, DEFAULT_ORDER);
  assert.equal(library.slots[0], tone.id);
});
