// Exercise actual browser and native readers/writers in both directions.
import assert from 'node:assert/strict';
import { mkdtemp, readFile, writeFile, rm } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import {
  PORTABLE_PARAMETER_SPECS, parsePresetFile, writePresetFile,
  createPresetDocument, createBankDocument, portableToneToBrowser, browserToneToPortable,
} from '../dist/amps/playground/preset-files.js';
import { DEFAULT_ORDER } from '../dist/amps/playground/effects.js';
import { restoreLibrary, serializeLibrary } from '../dist/amps/playground/presets.js';

const flag = process.argv.indexOf('--native');
if (flag < 0 || !process.argv[flag + 1]) throw new Error('Usage: node scripts/amp-preset-interop.mjs --native /path/to/AmpPresetFileTests');
const native = resolve(process.argv[flag + 1]);
const directory = await mkdtemp(join(tmpdir(), 'amp-preset-interop-'));
const execute = (args, succeeds = true) => {
  const result = spawnSync(native, args, { encoding: 'utf8', timeout: 15000 });
  if (result.error) throw result.error;
  if (succeeds) assert.equal(result.status, 0, 'Native codec rejected a shared file: ' + result.stdout + '\n' + result.stderr);
  else assert.notEqual(result.status, 0, 'Native codec accepted malformed shared JSON');
};
let roundtrips = 0;
function sameTone(expected, actual) {
  assert.equal(actual.name, expected.name);
  assert.deepEqual(actual.order, expected.order);
  assert.deepEqual(Object.keys(actual.parameters).sort(), PORTABLE_PARAMETER_SPECS.map(p => p.id).sort());
  for (const { id, min, max, kind } of PORTABLE_PARAMETER_SPECS) {
    const tolerance = kind === 'continuous' ? Math.max(1e-7, (max - min) * 2e-7) : 0;
    assert.ok(Math.abs(actual.parameters[id] - expected.parameters[id]) <= tolerance,
      id + ': ' + expected.parameters[id] + ' became ' + actual.parameters[id]);
  }
}
function sameDocument(expected, actual) {
  for (const field of ['format', 'version', 'kind', 'name', 'origin']) assert.equal(actual[field], expected[field]);
  assert.equal(actual.tones.length, expected.tones.length);
  expected.tones.forEach((tone, i) => sameTone(tone, actual.tones[i]));
}
function tone(seed) {
  const parameters = Object.fromEntries(PORTABLE_PARAMETER_SPECS.map(({ id, min, max, kind }, i) => {
    const fraction = seed === 0 ? 0 : seed === 1 ? 1 : ((i * 7 + seed * 13) % 101) / 100;
    const value = min + (max - min) * fraction;
    return [id, kind === 'continuous' ? value : Math.round(value)];
  }));
  if (seed > 1) {
    parameters['a.pitch.cents'] = 12.375;
    parameters['b.pitch.cents'] = -8.625;
  }
  return { name: 'Ámbar 🎸 ' + seed, parameters, order: [...DEFAULT_ORDER.slice(seed % 8), ...DEFAULT_ORDER.slice(0, seed % 8)] };
}
try {
  const sounds = Array.from({ length: 5 }, (_, i) => portableToneToBrowser(tone(i), 'user-interop-' + i));
  const library = { presets: sounds, slots: sounds.map(sound => sound.id) };
  const restored = restoreLibrary(serializeLibrary(library));
  for (const sound of sounds) sameTone(browserToneToPortable(sound), browserToneToPortable(restored.presets.find(p => p.id === sound.id)));
  const documents = [...sounds.map(sound => createPresetDocument(sound)), createBankDocument(library, 'Cross-engine performance')];
  for (const [index, expected] of documents.entries()) {
    const input = join(directory, 'browser-' + index + '.json'), output = join(directory, 'native-roundtrip-' + index + '.json');
    let browserText = writePresetFile(expected);
    if (index === 0) {
      browserText = browserText.replaceAll('"name": "Ámbar 🎸 0"', '"name": "\\ufeff\\u00a0Ámbar 🎸 0\\u00a0\\ufeff"');
      browserText = browserText.replace('"a.drive": 0', '"a.drive": 1e-999');
      sameDocument(expected, parsePresetFile(browserText));
    }
    await writeFile(input, browserText);
    execute(['--import', input, '--export', output]);
    sameDocument(expected, parsePresetFile(await readFile(output, 'utf8')));
    roundtrips++;
  }
  // Both prior schemas remain readable without enabling a new audible effect.
  for (const version of [1, 2]) for (const kind of ['preset', 'bank']) {
    const expected = JSON.parse(JSON.stringify(documents[kind === 'preset' ? 0 : documents.length - 1]));
    expected.tones.forEach(item => {
      if (version === 1) item.parameters['tone.mode'] = 1;
      for (const id of Object.keys(item.parameters)) {
        if (id.includes('.correction.')) item.parameters[id] = id.endsWith('.enabled') ? 0 : id.endsWith('.speed') ? 0.05 : 1;
      }
    });
    const legacy = JSON.parse(JSON.stringify(expected)); legacy.version = version;
    legacy.tones.forEach(item => {
      for (const id of Object.keys(item.parameters))
        if (id.includes('.correction.') || (version === 1 && id === 'tone.mode')) delete item.parameters[id];
    });
    const input = join(directory, 'legacy-v' + version + '-' + kind + '.json'), output = join(directory, 'upgraded-v' + version + '-' + kind + '.json');
    await writeFile(input, JSON.stringify(legacy));
    sameDocument(expected, parsePresetFile(JSON.stringify(legacy)));
    execute(['--import', input, '--export', output]);
    sameDocument(expected, parsePresetFile(await readFile(output, 'utf8')));
    roundtrips++;
  }
  execute(['--write-fixtures', directory]);
  for (const filename of ['native-preset.amp-preset.json', 'native-bank.amp-bank.json']) {
    const original = parsePresetFile(await readFile(join(directory, filename), 'utf8'));
    const imported = original.tones.map((item, i) => portableToneToBrowser(item, 'user-native-' + i));
    const persisted = restoreLibrary(serializeLibrary({ presets: imported, slots: Array.from({ length: 5 }, (_, i) => imported[i % imported.length].id) }));
    original.tones.forEach((item, i) => sameTone(item, browserToneToPortable(persisted.presets.find(p => p.id === imported[i].id))));
    const browser = original.kind === 'bank'
      ? createBankDocument({ presets: imported, slots: imported.map(item => item.id) }, original.name)
      : createPresetDocument(imported[0], original.name);
    original.tones.forEach((item, i) => sameTone(item, browser.tones[i]));
    const input = join(directory, 'browser-' + filename), output = join(directory, 'returned-' + filename);
    await writeFile(input, writePresetFile(browser));
    execute(['--import', input, '--export', output]);
    sameDocument(browser, parsePresetFile(await readFile(output, 'utf8')));
    roundtrips++;
  }
  const good = writePresetFile(documents[0]);
  const malformed = [
    good.replace('"tone.mode": 0', '"tone.mode": 0.5'),
    good.replace('"tone.mode": 0', '"tone.mode": 2'),
    good.replace('"version": 3', '"version": 1'),
    good.replace('"version": 3', '"version": 2'),
    good.replace('"a.correction.note.c": 0', '"a.correction.note.c": 0.5'),
    good.replace('"a.correction.note.c": 0', '"a.correction.note.c": 2'),
    good.replace('"a.correction.note.c": 0', '"a.correction.note.c": true'),
    good.replace('"a.correction.note.cs": 0', '"a.correction.note.db": 0'),
    good + '{}',
    good.replace('"version": 3', '"version": 4'),
    good.replace('"version": 3', '"version": true'),
    good.replace('"version": 3', '"version": 18446744073709551617'),
    good.replace('"a.drive": 0', '"a.drive": 18446744073709551616'),
    good.replace('"a.drive": 0', '"a.drive": -18446744073709551616'),
    good.replace('"a.drive": 0', '"a.drive": 100000000000000000000e-20'),
    good.replace('"a.drive": 0', '"a.drive": 1e4294967296'),
    good.replace('"a.drive": 0', '"a.drive": 1e-4294967296'),
    good.replace('"a.drive": 0', '"a.drive": 0.0000000000000000015e18'),
    good.replace('"a.synth.wave": 0', '"a.synth.wave": 0.0000000000000000001'),
    good.replace('"name": "Ámbar 🎸 0"', '"name": "\\u00a0\\ufeff"'),
    good.replace('"format":', '"format":"amp-playground","format":'),
    good.replace('"format":', '"for\\u006dat":"amp-playground","format":'),
    good.replace('"a.drive": 0', '"a.drive": 9'),
    good.replace('"a.drive": 0', '"a.drive": "0"'),
    good.replace('"a.drive": 0', '"a.drive": 1e999'),
    good.replace('"a.synth.wave": 0', '"a.synth.wave": 0.5'),
    good.replace('"kind": "preset"', '"kind": "bank"'),
    good.replace('"name": "Ámbar 🎸 0"', '"name": "\\ud800"'),
    good.replace('"name": "Ámbar 🎸 0"', '"name": "Good\\u0000evil"'),
  ];
  for (const [index, bad] of malformed.entries()) {
    assert.notEqual(bad, good, 'Malformed interop case did not modify fixture');
    assert.throws(() => parsePresetFile(bad));
    const input = join(directory, 'invalid-' + index + '.json'), output = join(directory, 'unchanged.json');
    await writeFile(input, bad); await writeFile(output, 'unchanged');
    execute(['--import', input, '--export', output], false);
    assert.equal(await readFile(output, 'utf8'), 'unchanged');
  }
  console.log('Preset interoperability passed: ' + roundtrips + ' file roundtrips, every portable parameter and stage, browser persistence, and ' + malformed.length + ' shared rejection cases.');
} finally {
  await rm(directory, { recursive: true, force: true });
}
