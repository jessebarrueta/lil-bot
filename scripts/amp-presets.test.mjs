import test from 'node:test';
import assert from 'node:assert/strict';
import { FACTORY_PRESETS, DEFAULT_SLOTS, restoreLibrary, serializeLibrary, sameTone } from '../dist/amps/playground/presets.js';
import { DEFAULT_DYNAMICS, normalizeDynamics } from '../dist/amps/playground/dynamics.js';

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
  assert.deepEqual(Object.keys(serialized.custom[0]).sort(), ['dynamics', 'id', 'morph', 'name', 'presetA', 'presetB']);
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
