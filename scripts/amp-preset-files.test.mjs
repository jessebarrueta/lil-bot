import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import {
  MAX_PRESET_FILE_BYTES, MAX_PRESET_FILE_DEPTH, PORTABLE_PARAMETER_SPECS,
  presetFileName, parsePresetFile, writePresetFile, validatePresetDocument,
  browserToneToPortable, portableToneToBrowser, createPresetDocument,
  createBankDocument, importPresetDocument, presetDownloadName,
} from '../dist/amps/playground/preset-files.js';
import { FACTORY_PRESETS, restoreLibrary, serializeLibrary, getSlotTone, updateSlotTone } from '../dist/amps/playground/presets.js';
import { DEFAULT_ORDER } from '../dist/amps/playground/effects.js';

const clone = value => JSON.parse(JSON.stringify(value));
const sound = () => createPresetDocument(FACTORY_PRESETS[0]);
const changed = mutate => { const document = sound(); mutate(document); return document; };
const parse = document => parsePresetFile(JSON.stringify(document));
const freshIds = () => { let id = 0; return () => 'user-import-' + (++id); };

test('portable IDs, real-unit ranges, and discrete choices match the native contract', () => {
  // Snapshot from amp-playground-v0.1.0-alpha.8/native/amp-playground/core/Parameters.cpp.
  // Production main keeps web assets; native development remains on its feature branch.
  const source = readFileSync(new URL('./fixtures/amp-native-parameters-alpha8.cpp', import.meta.url), 'utf8');
  const native = [...source.matchAll(/\{\s*"([^"]+)",\s*"[^"]*",\s*"[^"]*",\s*(-?[\d.]+)f,\s*(-?[\d.]+)f,\s*-?[\d.]+f,\s*ParameterKind::(\w+)/g)]
    .filter(([, id]) => !['output.gain', 'effects.bypass'].includes(id))
    .map(([, id, min, max, kind]) => ({ id, min: Number(min), max: Number(max), continuous: kind === 'Continuous' }));
  assert.equal(native.length, 93);
  assert.deepEqual(PORTABLE_PARAMETER_SPECS.map(({ id, min, max, kind }) => ({ id, min, max, continuous: kind === 'continuous' })), native);
  assert.equal(new Set(PORTABLE_PARAMETER_SPECS.map(spec => spec.id)).size, 93);
});

test('every browser factory sound survives a complete portable round trip', () => {
  for (const factory of FACTORY_PRESETS) {
    const document = createPresetDocument(factory);
    const decoded = parsePresetFile(writePresetFile(document));
    assert.deepEqual(decoded, document, factory.name);
    const restored = portableToneToBrowser(decoded.tones[0]);
    assert.deepEqual(browserToneToPortable(restored), document.tones[0], factory.name);
    assert.equal(Object.keys(document.tones[0].parameters).length, 93);
    for (const side of ['a', 'b']) {
      assert.equal(restored.effects[side].correctionEnabled, false);
      assert.equal(restored.effects[side].correctionAmount, 1);
      assert.equal(restored.effects[side].correctionSpeed, 0.05);
      assert.deepEqual(restored.effects[side].correctionNotes, Array(12).fill(true));
    }
  }
});

test('a native sound preserves all settings, fractional pitch cents, order, and a 40-codepoint name through browser persistence', () => {
  const document = sound();
  document.origin = 'native-studio';
  document.name = document.tones[0].name = '🎸'.repeat(40);
  const tone = document.tones[0];
  for (const [index, spec] of PORTABLE_PARAMETER_SPECS.entries()) {
    tone.parameters[spec.id] = spec.kind === 'continuous'
      ? spec.min + (spec.max - spec.min) * (index % 7 + 1) / 9
      : spec.min + index % (spec.max - spec.min + 1);
  }
  tone.parameters['a.pitch.cents'] = 17.8125;
  tone.parameters['b.pitch.cents'] = -39.375;
  tone.order.reverse();
  const initial = restoreLibrary(null);
  const imported = importPresetDocument(initial, parse(document), freshIds());
  imported.library.slots[3] = imported.imported[0].id;
  const restored = restoreLibrary(clone(serializeLibrary(imported.library)));
  const saved = restored.presets.find(preset => preset.id === imported.imported[0].id);
  assert.equal(Array.from(saved.name).length, 40);
  assert.equal(saved.effects.a.pitchCents, 17.8125);
  assert.equal(saved.effects.b.pitchCents, -39.375);
  assert.deepEqual(browserToneToPortable(saved), tone);
  assert.equal(restored.slots[3], saved.id);
});

test('exports omit output level, Clean comparison, tempo, audio, and camera data', () => {
  const state = { ...FACTORY_PRESETS[0], volume: 0.93, bypass: true, tempo: 179, audio: 'private', camera: 'private' };
  const document = createPresetDocument(state);
  assert.deepEqual(Object.keys(document), ['format', 'version', 'kind', 'name', 'origin', 'tones']);
  assert.deepEqual(Object.keys(document.tones[0]), ['name', 'parameters', 'order']);
  assert.equal(Object.hasOwn(document.tones[0].parameters, 'output.gain'), false);
  assert.equal(Object.hasOwn(document.tones[0].parameters, 'effects.bypass'), false);
  assert.equal(writePresetFile(document).includes('private'), false);
});

test('banks follow the five assigned slots in order and can repeat a sound', () => {
  const library = restoreLibrary(null);
  library.slots = ['orbit', 'warm-room', 'orbit', 'guitar-to-synth', 'soft-current'];
  const bank = createBankDocument(library, 'The evening set');
  assert.equal(bank.kind, 'bank');
  assert.equal(bank.tones.length, 5);
  assert.deepEqual(bank.tones.map(tone => tone.name), ['Orbit', 'Warm room', 'Orbit', 'Guitar to synth', 'Soft current']);
  assert.deepEqual(parsePresetFile(writePresetFile(bank)), bank);
  assert.throws(() => createBankDocument({ ...library, slots: ['missing', ...library.slots.slice(1)] }));
  assert.throws(() => createBankDocument({ ...library, slots: library.slots.slice(1) }));
});

test('preset import adds a new library entry without changing assignments or the input', () => {
  const library = restoreLibrary(null), before = clone(library);
  const result = importPresetDocument(library, sound(), freshIds());
  assert.deepEqual(library, before);
  assert.deepEqual(result.library.slots, library.slots);
  assert.equal(result.library.presets.length, library.presets.length + 1);
  assert.equal(result.imported[0].id, 'user-import-1');
  assert.equal(result.imported[0].factory, false);
  assert.deepEqual(result.library.presets.slice(0, library.presets.length), library.presets);
});

test('bank import preserves existing sounds and atomically creates five new assignments', () => {
  const library = restoreLibrary(null);
  const extra = portableToneToBrowser(sound().tones[0], 'user-before');
  library.presets.push(extra);
  const before = clone(library), bank = createBankDocument(library, 'Five');
  const result = importPresetDocument(library, bank, freshIds());
  assert.deepEqual(library, before);
  assert.equal(result.library.presets.length, library.presets.length + 5);
  assert.deepEqual(result.library.presets.slice(0, library.presets.length), library.presets);
  assert.deepEqual(result.library.slots, result.imported.map(tone => tone.id));
  assert.equal(new Set(result.library.slots).size, 5);
  assert.deepEqual(result.imported.map(tone => browserToneToPortable(tone)), bank.tones);
});

test('invalid fifth sound and exhausted ID generation leave the existing library unchanged', () => {
  const library = restoreLibrary(null), before = clone(library);
  const invalid = createBankDocument(library, 'Broken bank');
  invalid.tones[4].parameters['a.synth.cutoff'] = 9000;
  let allocated = 0;
  assert.throws(() => importPresetDocument(library, invalid, () => 'user-' + (++allocated)));
  assert.equal(allocated, 0, 'validate every sound before allocating IDs');
  assert.deepEqual(library, before);
  assert.throws(() => importPresetDocument(library, createBankDocument(library), () => 'user-same'), /unique/);
  assert.deepEqual(library, before);
});

test('names use Unicode codepoints, trim spaces, and reject controls or unpaired surrogates', () => {
  assert.equal(presetFileName('  Night drive  '), 'Night drive');
  assert.equal(presetFileName('🎸'.repeat(40)), '🎸'.repeat(40));
  for (const name of ['', ' ', '🎸'.repeat(41), 'Tone\n', '\tTone', 'Tone\u0000', 'Tone\u0085', '\ud800', '\udfff']) {
    assert.throws(() => presetFileName(name), undefined, JSON.stringify(name));
  }
  assert.throws(() => parse(changed(document => { document.tones[0].name = 'x'.repeat(41); })));
});

test('strict schema rejects unknown or missing fields, future versions, and malformed banks', () => {
  const changes = [
    document => { document.version = 4; },
    document => { document.format = 'another-format'; },
    document => { document.origin = 'unknown'; },
    document => { document.kind = 'collection'; },
    document => { document.kind = 'bank'; },
    document => { document.tones.push(clone(document.tones[0])); },
    document => { document.extra = true; },
    document => { delete document.origin; },
    document => { document.tones[0].extra = 1; },
    document => { document.tones[0].parameters['output.gain'] = 0.5; },
    document => { delete document.tones[0].parameters['a.drive']; },
    document => { document.tones[0].parameters = []; },
    document => { document.tones[0].order[1] = document.tones[0].order[0]; },
    document => { document.tones[0].order[7] = 'unknown'; },
    document => { document.tones[0].order.pop(); },
  ];
  for (const change of changes) assert.throws(() => parse(changed(change)));
});

test('all continuous ranges accept float32 endpoint noise but reject real out-of-range values', () => {
  for (const { id, min, max, kind } of PORTABLE_PARAMETER_SPECS) {
    if (kind !== 'continuous') continue;
    const tolerance = Math.max(1e-7, (max - min) * 1e-7);
    for (const bound of [min, max]) {
      const document = changed(value => { value.tones[0].parameters[id] = Math.fround(bound); });
      const actual = parse(document).tones[0].parameters[id];
      assert.ok(actual >= min && actual <= max, id + ' clamps float32 endpoint noise');
    }
    for (const value of [min - tolerance * 2, max + tolerance * 2]) {
      assert.throws(() => parse(changed(document => { document.tones[0].parameters[id] = value; })), undefined, id);
    }
  }
});

test('all discrete settings must be integral, and every parameter must be a finite number', () => {
  for (const { id, min, kind } of PORTABLE_PARAMETER_SPECS) {
    if (kind !== 'continuous') assert.throws(() => parse(changed(document => { document.tones[0].parameters[id] = min + 0.5; })), undefined, id);
    for (const value of ['0', true, null, Infinity, NaN]) {
      assert.throws(() => validatePresetDocument(changed(document => { document.tones[0].parameters[id] = value; })), undefined, id);
    }
  }
});

test('all accepted origin labels round trip while export remains browser-originated', () => {
  for (const origin of ['browser', 'native-live', 'native-studio']) {
    const document = changed(value => { value.origin = origin; });
    assert.equal(parsePresetFile(writePresetFile(document)).origin, origin);
  }
  assert.equal(createPresetDocument(FACTORY_PRESETS[0]).origin, 'browser');
});

test('ambiguous JSON, duplicate escaped fields, trailing data, and invalid strings are rejected', () => {
  const json = JSON.stringify(sound());
  const malformed = [
    json.replace('"format":', '"format":"amp-playground","format":'),
    json.replace('"format":', '"\\u0066ormat":"amp-playground","format":'),
    json.replace('"morph":0', '"morph":0,"\\u006dorph":0'),
    json + '{}',
    json + 'null',
    json.replace('"name":"Warm room"', '"name":"Bad\\q"'),
    json.replace('"name":"Warm room"', '"name":"Bad\\u0000"'),
    json.replace('"name":"Warm room"', '"name":"Bad\\ud800"'),
    json.replace('"name":"Warm room"', '"name":"Bad\\udfff"'),
    json.replace('"name":"Warm room"', '"name":"Bad\n"'),
    json.replace('"morph":0', '"morph":01'),
    json.replace('"morph":0', '"morph":+1'),
    json.replace('"morph":0', '"morph":1.'),
    json.replace('"morph":0', '"morph":1e'),
    json.replace('"morph":0', '"morph":1e999'),
    json.replace('"morph":0', '"morph":NaN'),
    '\ufeff' + json,
    json.slice(0, -1) + ',}',
    json.slice(0, -1),
    '',
  ];
  for (const value of malformed) assert.throws(() => parsePresetFile(value), undefined, value.slice(0, 70));
});

test('numeric tokens cap the integer portion at 18 digits before decimal or exponent conversion', () => {
  const json = JSON.stringify(sound());
  for (const number of [
    '18446744073709551617',
    '-18446744073709551616',
    '100000000000000000000e-20',
    '-100000000000000000000e-20',
    '100000000000000000000.0e-20',
  ]) {
    assert.throws(() => parsePresetFile(json.replace('"morph":0', '"morph":' + number)), /integer digits/, number);
  }
  // An 18-digit integer portion is safe in JUCE's int64 intermediate.
  const accepted = json.replace('"morph":0', '"morph":100000000000000000e-17');
  assert.equal(parsePresetFile(accepted).tones[0].parameters.morph, 1);
});

test('numeric exponents cap at three digits before conversion, including leading zeros', () => {
  const json = JSON.stringify(sound());
  for (const number of ['1e4294967296', '1e-4294967296', '1e+4294967296', '1e0000', '1e-0001']) {
    assert.throws(() => parsePresetFile(json.replace('"morph":0', '"morph":' + number)), /exponent digits/, number);
  }
  const accepted = json.replace('"morph":0', '"morph":1e-003');
  assert.equal(parsePresetFile(accepted).tones[0].parameters.morph, 0.001);
});

test('the byte limit counts UTF-8 and the depth limit counts containers', () => {
  const json = JSON.stringify(sound());
  const exactly = json + ' '.repeat(MAX_PRESET_FILE_BYTES - new TextEncoder().encode(json).length);
  assert.deepEqual(parsePresetFile(exactly), sound());
  assert.throws(() => parsePresetFile(exactly + ' '), /128 KiB/);
  assert.throws(() => parsePresetFile('🎸'.repeat(MAX_PRESET_FILE_BYTES / 4 + 1)), /128 KiB/);
  const nested = depth => '['.repeat(depth) + '0' + ']'.repeat(depth);
  assert.throws(() => parsePresetFile(nested(MAX_PRESET_FILE_DEPTH)), /missing or unsupported fields/);
  assert.throws(() => parsePresetFile(nested(MAX_PRESET_FILE_DEPTH + 1)), /nested too deeply/);
});

test('download names use recognizable extensions and remove path separators', () => {
  assert.equal(presetDownloadName(sound()), 'Warm room.amp-preset.json');
  const document = changed(value => { value.name = '../Night:drive?'; });
  assert.equal(presetDownloadName(document), '-Night-drive-.amp-preset.json');
  assert.equal(presetDownloadName(createBankDocument(restoreLibrary(null), 'Set one')), 'Set one.amp-bank.json');
  assert.deepEqual(sound().tones[0].order, DEFAULT_ORDER);
});


test('v1 and v2 files migrate with correction off and every note enabled', () => {
  const modern = sound();
  modern.tones[0].parameters['tone.mode'] = 0;
  for (const version of [1, 2]) {
    const legacy = clone(modern); legacy.version = version;
    for (const id of Object.keys(legacy.tones[0].parameters)) {
      if (id.includes('.correction.') || (version === 1 && id === 'tone.mode')) delete legacy.tones[0].parameters[id];
    }
    const expected = clone(modern);
    if (version === 1) expected.tones[0].parameters['tone.mode'] = 1; // Preserve legacy Blend even at a Morph endpoint.
    const migrated = parse(legacy);
    assert.equal(migrated.version, 3);
    assert.equal(migrated.tones[0].parameters.morph, 0);
    assert.deepEqual(migrated, expected);
    assert.equal(JSON.parse(writePresetFile(legacy)).version, 3);
    assert.throws(() => parse({ ...modern, version }), /settings/);
    assert.throws(() => parse({ ...legacy, version: 3 }), /settings/);
  }
});

test('mode remains a strict choice and retains the hidden B sound and Morph', () => {
  const original = { ...FACTORY_PRESETS[3], mode: 'single', morph: 0.73 };
  const document = createPresetDocument(original);
  assert.equal(document.version, 3);
  assert.equal(document.tones[0].parameters['tone.mode'], 0);
  const restored = portableToneToBrowser(parsePresetFile(writePresetFile(document)).tones[0]);
  assert.equal(restored.mode, 'single');
  assert.equal(restored.morph, 0.73);
  assert.deepEqual(restored.effects.b, original.effects.b);
  for (const mode of [-1, 2, 0.5, true, 'single', null]) {
    assert.throws(() => parse(changed(value => { value.tones[0].parameters['tone.mode'] = mode; })));
  }
});

test('independent correction keyboards survive sound and bank files, including an empty keyboard', () => {
  let library = restoreLibrary(null);
  const original = getSlotTone(library, 0);
  const current = {
    ...original, mode: 'single',
    effects: {
      ...original.effects,
      a: { ...original.effects.a, correctionEnabled: true, correctionAmount: 0.73, correctionSpeed: 0.125,
        correctionNotes: Array.from({ length: 12 }, (_, note) => [0, 4, 7].includes(note)) },
      b: { ...original.effects.b, correctionEnabled: true, correctionAmount: 0.4, correctionSpeed: 0.02,
        correctionNotes: Array(12).fill(false) },
    },
  };
  library.slots[1] = library.slots[0];
  library = updateSlotTone(library, 0, current);
  const persisted = restoreLibrary(clone(serializeLibrary(library)));
  assert.deepEqual(getSlotTone(persisted, 0).effects, current.effects);
  assert.deepEqual(getSlotTone(persisted, 1).effects, original.effects);
  const bank = createBankDocument(persisted, 'Independent keyboards');
  const imported = importPresetDocument(persisted, parsePresetFile(writePresetFile(bank)), freshIds());
  assert.deepEqual(getSlotTone(imported.library, 0).effects, current.effects);
  assert.deepEqual(getSlotTone(imported.library, 1).effects, original.effects);
  const sound = createPresetDocument(current, 'C major triad');
  assert.deepEqual(portableToneToBrowser(parsePresetFile(writePresetFile(sound)).tones[0]).effects, current.effects);
  assert.equal(bank.tones[0].parameters['a.correction.note.cs'], 0);
  assert.equal(bank.tones[1].parameters['a.correction.note.cs'], 1);
  assert.equal(bank.tones[0].parameters['b.correction.note.c'], 0);
});

test('correction note fields reject malformed banks atomically instead of dropping choices', () => {
  const library = restoreLibrary(null), before = clone(library);
  for (const value of [0.5, 2, -1, true, '1', null]) {
    const bank = createBankDocument(library, 'Invalid keyboard');
    bank.tones[4].parameters['b.correction.note.fs'] = value;
    let allocated = 0;
    assert.throws(() => importPresetDocument(library, bank, () => 'user-' + (++allocated)));
    assert.equal(allocated, 0);
    assert.deepEqual(library, before);
  }
  for (const mutate of [
    value => { delete value.tones[0].parameters['a.correction.note.c']; },
    value => { value.tones[0].parameters['a.correction.note.db'] = 1; },
  ]) assert.throws(() => parse(changed(mutate)), /settings/);
});

test('banks export each edited tab and bank imports replace drafts without mutating the input', () => {
  let library = restoreLibrary(null);
  library.slots[1] = library.slots[0];
  library = updateSlotTone(library, 0, { ...getSlotTone(library, 0), mode: 'single', morph: 0.62 });
  const bank = createBankDocument(library, 'Mixed modes');
  assert.equal(bank.tones[0].parameters['tone.mode'], 0);
  assert.equal(bank.tones[0].parameters.morph, 0.62);
  assert.equal(bank.tones[1].parameters['tone.mode'], 1);
  assert.equal(bank.tones[1].parameters.morph, 0);
  const original = clone(library);
  const imported = importPresetDocument(library, bank, freshIds());
  assert.deepEqual(library, original);
  assert.deepEqual(imported.library.slotEdits, Array(5).fill(null));
  assert.equal(getSlotTone(imported.library, 0).mode, 'single');
  assert.equal(getSlotTone(imported.library, 1).mode, 'blend');
  const singleImport = importPresetDocument(library, sound(), freshIds());
  assert.deepEqual(singleImport.library.slotEdits, library.slotEdits);
});
