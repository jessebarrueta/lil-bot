// The library owns sounds. The performance bank contains exactly five library IDs.
// Saved presets remain browser-local and never contain imported audio or camera data.
import { normalizeDynamics, DEFAULT_DYNAMICS } from './dynamics.js';

const tone = (id, name, presetA, presetB, morph) => {
  const dynamics = normalizeDynamics(DEFAULT_DYNAMICS);
  Object.freeze(dynamics.compressor);
  Object.freeze(dynamics.gate);
  Object.freeze(dynamics);
  return Object.freeze({ id, name, presetA, presetB, morph, dynamics, factory: true });
};
export const FACTORY_PRESETS = Object.freeze([
  tone('warm-room', 'Warm room', 'warm', 'clean', 0),
  tone('velvet-fuzz', 'Velvet fuzz', 'fuzz', 'warm', 0),
  tone('orbit', 'Orbit', 'space', 'clean', 0),
  tone('fuzz-in-space', 'Fuzz in space', 'fuzz', 'space', 0.6),
  tone('glass-house', 'Glass house', 'clean', 'space', 0.15),
  tone('warm-orbit', 'Warm orbit', 'warm', 'space', 0.5),
  tone('soft-focus', 'Soft focus', 'clean', 'warm', 0.35),
  tone('distant-sparks', 'Distant sparks', 'clean', 'space', 0.75),
]);
export const DEFAULT_SLOTS = Object.freeze(['warm-room', 'velvet-fuzz', 'orbit', 'fuzz-in-space', 'glass-house']);
const effects = new Set(['clean', 'warm', 'fuzz', 'space']);

export function validTone(value) {
  // Dynamics are normalized at the persistence boundary so pre-dynamics saves
  // remain valid; malformed routing or blend values still reject the entry.
  return value && typeof value === 'object' && !Array.isArray(value) && effects.has(value.presetA) && effects.has(value.presetB)
    && typeof value.morph === 'number' && Number.isFinite(value.morph) && value.morph >= 0 && value.morph <= 1;
}

export function sameTone(a, b) {
  if (!validTone(a) || !validTone(b) || a.presetA !== b.presetA || a.presetB !== b.presetB || Math.abs(a.morph - b.morph) >= 0.005) return false;
  const left = normalizeDynamics(a.dynamics), right = normalizeDynamics(b.dynamics);
  // The tolerance absorbs floating-point serialization noise but is smaller
  // than a useful threshold, ratio, gain, or envelope-control adjustment.
  for (const section of ['compressor', 'gate']) {
    for (const key of Object.keys(DEFAULT_DYNAMICS[section])) {
      const x = left[section][key], y = right[section][key];
      if (typeof x === 'number' ? Math.abs(x - y) > 1e-6 : x !== y) return false;
    }
  }
  return true;
}

export function restoreLibrary(saved) {
  const presets = FACTORY_PRESETS.map(p => ({ ...p, dynamics: normalizeDynamics(p.dynamics) }));
  const ids = new Set(presets.map(p => p.id));
  for (const candidate of Array.isArray(saved?.custom) ? saved.custom : []) {
    if (!validTone(candidate) || typeof candidate.id !== 'string' || !/^user-[A-Za-z0-9-]{1,90}$/.test(candidate.id)
      || ids.has(candidate.id) || typeof candidate.name !== 'string' || !candidate.name.trim()) continue;
    presets.push({ id: candidate.id, name: candidate.name.trim().slice(0, 40), presetA: candidate.presetA, presetB: candidate.presetB, morph: candidate.morph, dynamics: normalizeDynamics(candidate.dynamics), factory: false });
    ids.add(candidate.id);
  }
  const slots = DEFAULT_SLOTS.map((fallback, index) => ids.has(saved?.slots?.[index]) ? saved.slots[index] : fallback);
  return { presets, slots };
}

export function serializeLibrary(library) {
  // Use the same validation for writes and reads: persist complete sound state,
  // repair stale slots, and omit audio, camera data, and unknown properties.
  const candidates = Array.isArray(library?.presets) ? library.presets.filter(p => p && !p.factory) : [];
  const normalized = restoreLibrary({ custom: candidates, slots: library?.slots });
  return {
    custom: normalized.presets.filter(p => !p.factory).map(({ id, name, presetA, presetB, morph, dynamics }) => ({ id, name, presetA, presetB, morph, dynamics })),
    slots: normalized.slots,
  };
}
