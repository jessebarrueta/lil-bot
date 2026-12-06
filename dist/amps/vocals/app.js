import { NOTES, SCALES, CHARACTERS, ANCHOR_MODES, PRESETS, DEFAULTS, MAX_BYTES, MAX_SECONDS,
  normalizeSettings, migrateLegacySettings, tuningResponse, applyPreset, matchingPreset, noteMask, toggleNote, noteName } from './settings.js';
import { encodeWav } from './render.js';
import { DEMO, decodeDemo } from './demo.js';
import { isPlaybackShortcut } from './keyboard.js';
import { pianoRoll } from './roll.js';

const $ = id => document.getElementById(id);
const storageKey = 'enormousbrain.vocal-studio.v2';
let settings = { ...DEFAULTS };
try {
  const current = localStorage.getItem(storageKey);
  settings = current ? normalizeSettings(JSON.parse(current))
    : migrateLegacySettings(JSON.parse(localStorage.getItem('enormousbrain.vocal-studio.v1') || 'null'));
} catch { /* Storage is optional. */ }
let context, worker, source, processed, sourceId = 0, requestId = 0, importId = 0, renderTimer, demoAbort;
let loading = false, busy = false, stale = true, readings = [], peak = 0, wave = [], filename = 'vocal';
let playing = false, node, nodeGain, position = 0, startedAt = 0, playId = 0, looping = true;
let lastInput = -1, lastTarget = -1;
const noteButtons = [], presetButtons = [], characterButtons = [];
const rangeIds = ['amount', 'retune', 'anchorWindow', 'mix', 'hold', 'release', 'brightness', 'output', 'consonants'];
const roll = pianoRoll(changed, at => {
  if (playing) playAt(at).catch(playFailed);
  else { position=at; draw(); }
});
const usingRoll = () => settings.vocoder && $('carrier').value === 'roll';

const clock = seconds => `${Math.floor(Math.max(0, seconds) / 60)}:${String(Math.floor(Math.max(0, seconds) % 60)).padStart(2, '0')}`;
const sliderFill = element => element.style.setProperty('--fill', `${100 * (Number(element.value) - Number(element.min)) / (Number(element.max) - Number(element.min))}%`);

function status(message, error = false) {
  $('status').textContent = message;
  $('status').parentElement.classList.toggle('error', error);
}
function audioContext() {
  if (!context) {
    const Constructor = window.AudioContext || window.webkitAudioContext;
    if (!Constructor) throw new Error('This browser does not support Web Audio. Try a current Safari, Chrome, Firefox or Edge.');
    context = new Constructor({ sampleRate: 48000 });
  }
  return context;
}
function audioBuffer(channels, sampleRate) {
  const buffer = audioContext().createBuffer(channels.length, channels[0].length, sampleRate);
  channels.forEach((channel, index) => buffer.copyToChannel(channel, index));
  return buffer;
}
function renderWorker() {
  if (worker) return worker;
  worker = new Worker(new URL('./worker.js', import.meta.url), { type: 'module' });
  worker.onmessage = ({ data }) => {
    if (data.sourceId !== sourceId || data.id !== requestId || !source) return;
    if (data.type === 'progress') { $('progress').value = data.value; return; }
    if (data.type === 'error') { renderFailed(data.message); return; }
    if (data.type !== 'done') return;
    try {
      processed = audioBuffer(data.channels, data.sampleRate);
      readings = data.readings; peak = data.peak; busy = false; stale = false;
      roll.analyze(readings);
      if (playing && !$('original').checked) playAt(currentPosition()).catch(playFailed);
      status(peak > 1 ? 'The output is clipping. Open Make it yours and lower Output before exporting.'
        : usingRoll() && !roll.notes().length ? 'Empty piano roll. Add notes below to hear the vocoder.'
        : 'Ready. Play your sound, or switch to the original to compare.', peak > 1);
      updateAvailability(); draw();
    } catch (error) { renderFailed(error.message); }
  };
  worker.onerror = event => {
    event.preventDefault(); worker?.terminate(); worker = null;
    renderFailed('Audio processing could not start. Retry, or reload in a current browser.');
  };
  return worker;
}
function renderFailed(message) {
  busy = false; stale = true; status(message || 'Rendering failed. Try again.', true);
  updateAvailability(); clearNotes();
}
function sendSource() {
  if (!source) return;
  const channels = Array.from({ length: source.numberOfChannels }, (_, n) => source.getChannelData(n).slice());
  renderWorker().postMessage({ type: 'load', sourceId, sampleRate: source.sampleRate, channels }, channels.map(channel => channel.buffer));
}
function beginRender() {
  clearTimeout(renderTimer);
  if (!source || loading) return;
  busy = true; stale = true; $('progress').value = 0;
  status(processed ? 'Updating sound… you can keep listening to the previous render.' : 'Rendering your sound on this device…');
  updateAvailability();
  try {
    if (!worker) sendSource();
    renderWorker().postMessage({ type: 'render', sourceId, id: requestId, settings, score: usingRoll() ? roll.notes() : null });
  } catch (error) { renderFailed(error.message); }
}
function changed() {
  settings = normalizeSettings(settings); requestId++; stale = true; clearTimeout(renderTimer);
  worker?.postMessage({ type: 'cancel' });
  try { localStorage.setItem(storageKey, JSON.stringify(settings)); } catch { /* Private browsing can disable storage. */ }
  updateSettings(); clearNotes();
  if (source && !loading) { busy = true; status('Updating sound…'); renderTimer = setTimeout(beginRender, 350); }
  updateAvailability();
}
function updateSettings() {
  for (const id of rangeIds) {
    $(id).value = settings[id]; sliderFill($(id));
    $(`${id}-value`).textContent = `${settings[id]}${['retune', 'hold', 'release', 'anchorWindow'].includes(id) ? ' ms' : id === 'output' ? ' dB' : '%'}`;
  }
  $('tune').checked = settings.tune;
  $('vocoder').checked = settings.vocoder;
  $('plain-synth').hidden = settings.vocoder;
  $('robot').hidden = !settings.vocoder;
  $('blend-label').textContent = settings.vocoder ? 'Vocoder blend' : 'Synth blend';
  $('blend-end').textContent = settings.vocoder ? 'Pure vocoder' : 'Pure synth';
  $('brightness').disabled = settings.vocoder;
  $('octave').disabled = usingRoll();
  $('no-notes').textContent = usingRoll() ? 'Tuning is bypassed. The vocoder still plays the piano roll.'
    : 'No notes selected. Tuning is bypassed. The synth follows your original pitch.';
  for (const id of ['root', 'scale', 'octave', 'anchor']) $(id).value = settings[id];
  const mask = noteMask(settings);
  noteButtons.forEach((button, note) => button.setAttribute('aria-pressed', String(Boolean(mask & (1 << note)))));
  $('no-notes').hidden = mask !== 0;
  const preset = matchingPreset(settings);
  presetButtons.forEach((button, n) => button.setAttribute('aria-pressed', String(n === preset)));
  characterButtons.forEach((button, n) => button.setAttribute('aria-pressed', String(n === settings.character)));
  $('preset-label').textContent = preset < 0 ? 'YOUR SOUND' : PRESETS[preset].name.toUpperCase();
  $('preset-description').textContent = preset < 0 ? 'A little of this, a little of you. Your custom sound.' : PRESETS[preset].description;
  if (settings.vocoder) {
    $('preset-label').textContent = 'VOCODER';
    $('preset-description').textContent = 'Choosing a preset switches back to the plain synth. Your piano roll stays with this take.';
  }
  const response = tuningResponse(settings), milliseconds = response.speed * 1000;
  $('retune-value').textContent = `${Number(milliseconds.toFixed(1))} ms`;
  $('retune').setAttribute('aria-valuetext', `${Number(milliseconds.toFixed(1))} milliseconds effective retune`);
  $('tune-response').textContent = !settings.tune ? 'Tuning is off.' : settings.amount >= 100
    ? 'Hard lock · fastest retune, with short gaps held.'
    : settings.amount > 25 ? 'Full correction · faster response and a firmer note lock.' : 'Natural range · 25% reaches full gentle correction.';
  $('amount').disabled = !settings.tune;
  $('retune').disabled = !settings.tune || settings.amount >= 100;
  $('anchor').disabled = !settings.tune;
  $('anchor-window-control').hidden = settings.anchor === 0;
  $('anchorWindow').disabled = !settings.tune || settings.anchor === 0;
  $('anchor-hint').textContent = settings.anchor === 0 ? 'Follow pitch throughout the take, including slides and runs.'
    : settings.anchor === 1 ? 'Choose from the opening vowel, then hold that target through scoops and fading tails. A vocal break starts a new note.'
    : 'Anchor the opening vowel, but follow a new pitch when it stays steady. Short or fading slides keep the previous target.';
}
function updateAvailability() {
  $('play').disabled = !source || loading || (!processed && !$('original').checked);
  roll.sync(usingRoll(),!stale && !busy, playing, settings.mix, $('original').checked);
  $('original').disabled = !source || loading;
  $('seek').disabled = !source || loading;
  $('download').disabled = !processed || busy || stale || peak > 1 || loading;
  if (usingRoll() && settings.mix === 100 && !roll.notes().length) $('download').disabled = true;
  $('render').hidden = !source || busy || !stale || loading;
  $('progress').hidden = !busy;
  $('play-label').textContent = playing ? 'Pause' : 'Play';
  $('play-icon').textContent = playing ? 'Ⅱ' : '▶';
  $('duration').textContent = clock(source?.duration || 0);
  $('seek').max = source?.duration || 1;
  $('export-label').textContent = peak > 1 && !stale ? 'Lower Output to avoid clipping.' : 'Take your sound with you.';
  $('export-detail').textContent = processed && !stale
    ? `${processed.numberOfChannels === 1 ? 'Mono' : 'Stereo'} WAV · ${processed.sampleRate / 1000} kHz · 16-bit PCM · ${clock(processed.duration)}`
    : 'Rendered WAV · original length · 16-bit PCM';
}
function beginImport() {
  const token = ++importId;
  demoAbort?.abort(); demoAbort = null;
  pause(); clearTimeout(renderTimer); worker?.postMessage({ type: 'cancel' });
  requestId++; sourceId++; source = null; processed = null; readings = []; wave = []; peak = 0;
  position = 0; loading = true; busy = false; stale = true; $('original').checked = false;
  roll.load(0);
  $('source-name').textContent = 'Opening your take…'; $('source-detail').textContent = 'Decoding audio locally';
  $('clip-label').textContent = 'OPENING AUDIO'; $('clip-info').textContent = 'LOCAL AUDIO';
  status('Opening audio on this device…'); updateAvailability(); clearNotes(); draw();
  return token;
}
function finishImport(buffer, name, kind, token) {
  if (token !== importId) return;
  if (buffer.numberOfChannels > 2 || !buffer.length || buffer.duration > MAX_SECONDS) throw new Error('Choose a mono or stereo clip no longer than 3 minutes.');
  source = buffer; filename = name.replace(/\.[^.]+$/, '') || 'vocal'; loading = false;
  $('source-name').textContent = name; $('source-detail').textContent = 'Click or drop to replace';
  $('clip-label').textContent = kind === 'demo' ? `${DEMO.title.toUpperCase()} / DRY VOCAL` : 'YOUR VOCAL';
  $('clip-info').textContent = `${buffer.numberOfChannels === 1 ? 'MONO' : 'STEREO'} / ${buffer.sampleRate / 1000} kHz`;
  wave = Array.from({ length: 640 }, (_, bin) => {
    const start = Math.floor(bin * buffer.length / 640), end = Math.floor((bin + 1) * buffer.length / 640);
    let maximum = 0;
    for (let channel = 0; channel < buffer.numberOfChannels; channel++) {
      const samples = buffer.getChannelData(channel);
      for (let i = start; i < end; i++) maximum = Math.max(maximum, Math.abs(samples[i]) || 0);
    }
    return maximum;
  });
  roll.load(source.duration,wave);
  try { sendSource(); beginRender(); } catch (error) { renderFailed(error.message); }
  updateAvailability(); draw();
}
function importFailed(error, token) {
  if (token !== importId) return;
  loading = false; $('source-name').textContent = 'Try another audio file'; $('source-detail').textContent = 'Click or drop to choose';
  $('clip-label').textContent = 'YOUR TAKE GOES HERE';
  status(error.message || 'This file could not be decoded. Try a WAV, MP3 or M4A supported by your browser.', true);
  updateAvailability(); draw();
}
async function importFile(file) {
  if (!file) return;
  const token = beginImport();
  try {
    if (file.size > MAX_BYTES) throw new Error('Choose an audio file smaller than 64 MB.');
    const data = await file.arrayBuffer();
    if (token !== importId) return;
    let decoded;
    try { decoded = await audioContext().decodeAudioData(data); }
    catch { throw new Error('This file could not be decoded. Try a WAV, MP3 or M4A supported by your browser.'); }
    finishImport(decoded, file.name, 'local', token);
  } catch (error) { importFailed(error, token); }
}

async function importDemo() {
  const token = beginImport(), controller = new AbortController();
  demoAbort = controller;
  $('source-name').textContent = `Loading ${DEMO.title}…`;
  $('source-detail').textContent = 'Fetching the featured vocal';
  status('Loading the demo. Processing will happen on this device.');
  try {
    const buffer = await decodeDemo({ signal: controller.signal, decode: bytes => audioContext().decodeAudioData(bytes) });
    finishImport(buffer, `${DEMO.title} — dry vocal`, 'demo', token);
  } catch (error) {
    if (token === importId && !controller.signal.aborted) {
      importFailed(error, token);
    }
  } finally { if (demoAbort === controller) demoAbort = null; }
}

function currentPosition() {
  if (!playing || !context || !source) return position;
  const elapsed = position + context.currentTime - startedAt;
  return looping ? elapsed % source.duration : Math.min(elapsed, source.duration);
}
function stopNode() {
  if (!node) return;
  const old = node, gain = nodeGain, now = context.currentTime;
  node = null; nodeGain = null;
  old.onended = () => { old.disconnect(); gain.disconnect(); };
  gain.gain.cancelScheduledValues(now); gain.gain.setValueAtTime(gain.gain.value, now); gain.gain.linearRampToValueAtTime(0, now + .012);
  try { old.stop(now + .015); } catch { old.disconnect(); gain.disconnect(); }
}
async function playAt(offset = position) {
  const token = ++playId, ctx = audioContext();
  await ctx.resume();
  if (token !== playId || !source || loading) return;
  const buffer = $('original').checked ? source : processed;
  if (!buffer) return;
  const next = ctx.createBufferSource(), gain = ctx.createGain();
  next.buffer = buffer; next.loop = looping;
  gain.gain.setValueAtTime(0, ctx.currentTime); gain.gain.linearRampToValueAtTime(1, ctx.currentTime + .015);
  next.connect(gain); gain.connect(ctx.destination);
  stopNode(); node = next; nodeGain = gain;
  position = offset >= source.duration ? 0 : Math.max(0, offset); startedAt = ctx.currentTime; playing = true;
  next.onended = () => { if (node !== next) return; next.disconnect(); gain.disconnect(); node = nodeGain = null; playing = false; position = 0; updateAvailability(); clearNotes(); draw(); };
  next.start(ctx.currentTime, position); updateAvailability();
}
function playFailed(error) { pause(); status(error.message || 'Playback could not start. Press Play to try again.', true); }
function pause() { position = currentPosition(); playing = false; playId++; stopNode(); updateAvailability(); clearNotes(); draw(); }
function clearNotes() { showNotes(-1, -1); }
function showNotes(input, target) {
  if (input === lastInput && target === lastTarget) return;
  lastInput = input; lastTarget = target;
  noteButtons.forEach((button, n) => { button.classList.toggle('input', input >= 0 && input % 12 === n); button.classList.toggle('target', target >= 0 && target % 12 === n); });
  $('input-note').textContent = input < 0 ? '—' : noteName(input);
  $('target-note').textContent = target < 0 ? '—' : noteName(target);
}
function displayNotes(at) {
  if (!playing || stale || !readings.length) { clearNotes(); return; }
  let low = 0, high = readings.length - 1, index = -1;
  while (low <= high) { const mid = (low + high) >>> 1; if (readings[mid].time <= at) { index = mid; low = mid + 1; } else high = mid - 1; }
  const reading = readings[index];
  const input = reading?.frequency > 0 ? Math.round(69 + 12 * Math.log2(reading.frequency / 440)) : -1;
  showNotes(input, input >= 0 && !$('original').checked ? reading.target : -1);
}
function draw() {
  const canvas = $('waveform'), ctx = canvas.getContext('2d');
  if (!ctx) return;
  const rect = canvas.getBoundingClientRect(), dpr = Math.min(window.devicePixelRatio || 1, 2);
  const width = Math.max(1, Math.round(rect.width * dpr)), height = Math.max(1, Math.round(rect.height * dpr));
  if (canvas.width !== width || canvas.height !== height) { canvas.width = width; canvas.height = height; }
  ctx.clearRect(0, 0, width, height);
  const at = currentPosition(), fraction = source ? at / source.duration : 0;
  if (wave.length) {
    const count = Math.floor(width / (3 * dpr)), maximum = Math.max(.01, ...wave);
    for (let i = 0; i < count; i++) {
      const amplitude = wave[Math.min(wave.length - 1, Math.floor(i * wave.length / count))] / maximum;
      const barHeight = Math.max(1, amplitude * height * .78);
      ctx.fillStyle = i / count <= fraction ? '#d65c32' : '#9a9d87';
      ctx.fillRect(i * width / count, (height - barHeight) / 2, Math.max(1, 1.8 * dpr), barHeight);
    }
    ctx.fillStyle = '#d65c32'; ctx.fillRect(fraction * (width - dpr), 0, dpr, height);
  }
  $('waveform-empty').hidden = Boolean(wave.length);
  $('seek').value = at; sliderFill($('seek'));
  $('position').textContent = clock(at); $('seek').setAttribute('aria-valuetext', `${clock(at)} of ${clock(source?.duration || 0)}`);
  displayNotes(at);
  roll.playhead(at,playing);
}
function animate() { if (playing) draw(); requestAnimationFrame(animate); }

PRESETS.forEach((preset, n) => {
  const button = document.createElement('button'); button.type = 'button'; button.className = 'preset';
  const number = document.createElement('span'); number.className = 'number'; number.textContent = `0${n + 1}`; number.setAttribute('aria-hidden', 'true');
  const name = document.createElement('span'); name.textContent = preset.name; button.append(number, name);
  button.addEventListener('click', () => { settings = applyPreset(settings, n); changed(); });
  $('presets').append(button); presetButtons.push(button);
});
CHARACTERS.forEach((name, n) => {
  const button = document.createElement('button'); button.type = 'button'; button.className = 'character'; button.textContent = name;
  button.addEventListener('click', () => { settings.character = n; changed(); });
  $('characters').append(button); characterButtons.push(button);
});
for (const [id, options] of [['root', NOTES], ['scale', SCALES], ['anchor', ANCHOR_MODES]]) options.forEach((name, n) => { const option = document.createElement('option'); option.value = n; option.textContent = name; $(id).append(option); });
NOTES.forEach((name, note) => {
  const button = document.createElement('button'); button.type = 'button'; button.className = `note${name.includes('#') ? ' black' : ''}`; button.textContent = name;
  button.setAttribute('aria-label', `Allow ${name.replace('#', ' sharp')}`);
  button.addEventListener('click', () => { settings = toggleNote(settings, note); changed(); });
  $('keyboard').append(button); noteButtons.push(button);
});
rangeIds.forEach(id => $(id).addEventListener('input', () => { settings[id] = Number($(id).value); changed(); }));
['root', 'scale', 'octave', 'anchor'].forEach(id => $(id).addEventListener('change', () => {
  if (id === 'scale' && Number($('scale').value) === 5 && settings.scale !== 5) settings.notes = noteMask(settings);
  settings[id] = Number($(id).value); changed();
}));
$('tune').addEventListener('change', () => { settings.tune = $('tune').checked; changed(); });
$('carrier').addEventListener('change', changed);
$('vocoder').addEventListener('change', () => {
  settings.vocoder = $('vocoder').checked;
  if (settings.vocoder && settings.mix === 0) settings.mix = 100;
  changed();
});
$('audio-file').addEventListener('change', event => { importFile(event.target.files[0]); event.target.value = ''; });
const drop = $('drop-zone');
drop.addEventListener('dragover', event => { event.preventDefault(); drop.classList.add('dragover'); });
drop.addEventListener('dragleave', () => drop.classList.remove('dragover'));
drop.addEventListener('drop', event => { event.preventDefault(); drop.classList.remove('dragover'); importFile(event.dataTransfer.files[0]); });
// Prevent a missed drop from navigating away and discarding the current studio.
window.addEventListener('dragover', event => { if (event.dataTransfer.types.includes('Files')) event.preventDefault(); });
window.addEventListener('drop', event => { if (event.dataTransfer.types.includes('Files')) event.preventDefault(); });
$('demo').addEventListener('click', importDemo);
$('render').addEventListener('click', () => { requestId++; beginRender(); });
$('play').addEventListener('click', () => playing ? pause() : playAt().catch(playFailed));
document.addEventListener('keydown', event => {
  if (!isPlaybackShortcut(event) || $('play').disabled) return;
  event.preventDefault();
  if (!event.repeat) playing ? pause() : playAt().catch(playFailed);
});
$('original').addEventListener('change', () => { if (playing) playAt(currentPosition()).catch(playFailed); updateAvailability(); clearNotes(); });
$('loop').addEventListener('change', () => { const at = currentPosition(); looping = $('loop').checked; if (playing) playAt(at).catch(playFailed); });
$('seek').addEventListener('input', () => { const at = Number($('seek').value); if (playing) playAt(at).catch(playFailed); else { position = at; draw(); } });
$('download').addEventListener('click', () => {
  if (!processed || stale || busy || peak > 1) return;
  try {
    const channels = Array.from({ length: processed.numberOfChannels }, (_, n) => processed.getChannelData(n));
    const url = URL.createObjectURL(new Blob([encodeWav(channels, processed.sampleRate)], { type: 'audio/wav' }));
    const anchor = document.createElement('a'); anchor.href = url; anchor.download = `${filename.replace(/[^a-z0-9._-]+/gi, '-').slice(0, 90)}-vocal-studio.wav`;
    document.body.append(anchor); anchor.click(); anchor.remove(); setTimeout(() => URL.revokeObjectURL(url), 60000);
    status('WAV download started. It has the same length and start position as your take.');
  } catch (error) { status(error.message || 'Could not export this WAV.', true); }
});
window.addEventListener('pagehide', pause);
new ResizeObserver(draw).observe($('waveform'));
updateSettings(); updateAvailability(); draw(); requestAnimationFrame(animate);
