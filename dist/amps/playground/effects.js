// Complete, bounded sound settings shared by the editor, engine, and library.
// The four models provide starting points; each A/B side keeps its own settings.
export const PRESETS = Object.freeze([
  Object.freeze({ id: 'clean', name: 'Glass', description: 'Clear, bright, and close.', drive: 0, tone: 8800, delay: 0, feedback: 0, reverb: 0.06 }),
  Object.freeze({ id: 'warm', name: 'Warm room', description: 'Soft overdrive and a little room.', drive: 0.24, tone: 3900, delay: 0.08, feedback: 0.19, reverb: 0.15 }),
  Object.freeze({ id: 'fuzz', name: 'Velvet fuzz', description: 'Thick fuzz with a rounded edge.', drive: 0.86, tone: 2700, delay: 0.07, feedback: 0.16, reverb: 0.10 }),
  Object.freeze({ id: 'space', name: 'Orbit', description: 'Dotted-eighth echoes and a wide tail.', drive: 0.08, tone: 6700, delay: 0.39, feedback: 0.47, reverb: 0.40 }),
]);

export const EFFECT_STAGES = Object.freeze([
  Object.freeze({ id: 'gate', label: 'Noise gate' }),
  Object.freeze({ id: 'compressor', label: 'Compressor' }),
  Object.freeze({ id: 'drive', label: 'Drive / fuzz' }),
  Object.freeze({ id: 'filter', label: 'Tone filter' }),
  Object.freeze({ id: 'delay', label: 'Delay' }),
  Object.freeze({ id: 'reverb', label: 'Reverb' }),
]);
export const DEFAULT_ORDER = Object.freeze(EFFECT_STAGES.map(stage => stage.id));
export const DELAY_BEATS = Object.freeze([0.25, 0.5, 0.75, 1, 1.5, 2]);

const models = new Map(PRESETS.map(preset => [preset.id, preset]));
const object = value => value && typeof value === 'object' && !Array.isArray(value) ? value : {};
const number = (value, fallback, min, max) => typeof value === 'number' && Number.isFinite(value) ? Math.max(min, Math.min(max, value)) : fallback;

export function effectDefaults(presetId = 'warm') {
  const preset = models.get(presetId) || models.get('warm');
  return {
    drive: preset.drive,
    tone: preset.tone,
    delay: preset.delay,
    feedback: preset.feedback,
    reverb: preset.reverb,
    delayTime: 0.31,
    delaySync: true,
    delayBeats: 0.75,
  };
}

function normalizeSide(value, presetId) {
  const source = object(value), defaults = effectDefaults(presetId);
  return {
    drive: number(source.drive, defaults.drive, 0, 1),
    tone: number(source.tone, defaults.tone, 200, 12000),
    delay: number(source.delay, defaults.delay, 0, 0.8),
    feedback: number(source.feedback, defaults.feedback, 0, 0.8),
    reverb: number(source.reverb, defaults.reverb, 0, 0.8),
    delayTime: number(source.delayTime, defaults.delayTime, 0.04, 1.5),
    delaySync: typeof source.delaySync === 'boolean' ? source.delaySync : defaults.delaySync,
    delayBeats: DELAY_BEATS.includes(source.delayBeats) ? source.delayBeats : defaults.delayBeats,
  };
}

// Older saved tones inherit the defaults of their selected models, not a new
// generic sound. Unknown fields never enter the engine or persisted snapshot.
export function normalizeEffects(value, presetA = 'warm', presetB = 'space') {
  const source = object(value);
  return { a: normalizeSide(source.a, presetA), b: normalizeSide(source.b, presetB) };
}

// A permutation describes one serial path. Never accept arbitrary graph edges,
// repeated stages, or partial chains from imported/obsolete browser settings.
export function normalizeOrder(value) {
  return Array.isArray(value) && value.length === DEFAULT_ORDER.length
    && new Set(value).size === DEFAULT_ORDER.length
    && DEFAULT_ORDER.every(stage => value.includes(stage))
    ? [...value] : [...DEFAULT_ORDER];
}
