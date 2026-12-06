const $ = id => document.getElementById(id);
const commandButtons = [...document.querySelectorAll('[data-command]')];
// Older JUCE launches escaped only the fragment's '=' delimiter. Accept that
// precise legacy form as well as the canonical one, never general URL decoding.
const session = /^#session(?:=|%3[dD])([a-fA-F0-9]{64})$/.exec(location.hash)?.[1] || '';
const validSession = session.length === 64;
// Keep the launch secret in memory. An explicit retry restores only the fragment
// for the next page load; it never enters a request URL or persistent storage.
if (validSession) history.replaceState(null, '', location.pathname + location.search);
const clientId = [...crypto.getRandomValues(new Uint8Array(16))].map(byte => byte.toString(16).padStart(2, '0')).join('');
let connected = false;
let closed = false;
let generation = 0;
let sequence = 0;
let polling = 0;
let stateRequestRunning = false;
let eventTimer = 0;
let sending = false;
let activeEvent = null;
let cameraRequested = false;
let cameraRequestId = 0;
let camera = null;
let cameraLoading = null;
let lastCommandSerial = -1;
let lastTelemetryAt = 0;
let pendingStatus = null;
let pendingCandidate = null;
const commands = [];

function setText(element, text) { if (element.textContent !== text) element.textContent = text; }

function renderConnection(state, message) {
  $('connection-badge').dataset.state = state;
  setText($('connection-badge'), state === 'connected' ? 'Connected' : state === 'connecting' ? 'Connecting' : 'Disconnected');
  setText($('connection-status'), message);
  commandButtons.forEach(button => { button.disabled = !connected; });
  $('camera-toggle').disabled = !connected;
  $('disconnect').disabled = !connected;
  $('retry-connection').hidden = connected || state === 'connecting' || !validSession;
  if (!connected) {
    $('camera-status').dataset.error = 'false';
    setText($('camera-status'), state === 'connecting'
      ? 'Waiting for the plug-in connection before the camera can be enabled.'
      : validSession
        ? 'Camera is off while the plug-in is disconnected. Retry the connection above, or reopen the companion from the plug-in.'
        : 'Open this companion from Camera / keys in the plug-in to enable its camera controls.');
  } else if (!cameraRequested && !camera?.active) {
    setText($('camera-status'), 'Camera is off. Choose Enable camera to request access in your browser. Number keys and buttons are ready.');
  }
}

function applyState(state) {
  if (!state || !state.enabled || !state.connected) throw new Error('This companion is disconnected. Reopen it from the plug-in.');
  if (Number.isSafeInteger(state.commandSerial) && state.commandSerial !== lastCommandSerial) {
    lastCommandSerial = state.commandSerial;
    const command = state.lastCommand;
    if (Number.isInteger(command) && command >= 0 && command <= 5) {
      commandButtons.forEach(button => { button.dataset.active = String(Number(button.dataset.command) === command); });
      setText($('last-action'), command === 0 ? 'Last applied: Clean guitar · effects off' : `Last applied: Slot ${command}`);
    }
  }
}

async function request(path, body, { client = true, keepalive = false } = {}) {
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), 2500);
  try {
    const headers = { Authorization: `Bearer ${session}` };
    if (client) headers['X-Amp-Client'] = clientId;
    if (body !== undefined) headers['Content-Type'] = 'application/json';
    const response = await fetch(path, {
      method: body === undefined ? 'GET' : 'POST', headers,
      ...(body === undefined ? {} : { body: JSON.stringify(body) }),
      cache: 'no-store', credentials: 'omit', signal: controller.signal, keepalive,
    });
    if (!response.ok) throw new Error(response.status === 401
      ? 'This session has expired. Reopen the companion from the plug-in.'
      : response.status === 409
        ? 'This companion was disconnected or replaced. Retry connection to reconnect to this plug-in.'
        : `The local plug-in connection failed (HTTP ${response.status}). Reopen the companion from the plug-in, or retry the connection.`);
    const result = await response.json();
    if (result.ok !== true) throw new Error('The plug-in did not accept the connection. Reopen the companion.');
    return result;
  } catch (error) {
    if (error.name === 'AbortError') throw new Error('The plug-in did not respond in time. Keep your DAW open, then retry the connection.');
    if (error.name === 'TypeError') throw new Error('Could not reach the local plug-in. Keep your DAW open, then retry the connection.');
    throw error;
  } finally { clearTimeout(timeout); }
}

function lostConnection(message) {
  if (closed) return;
  connected = false;
  generation += 1;
  clearTimeout(polling);
  clearTimeout(eventTimer);
  commands.length = 0;
  pendingStatus = pendingCandidate = null;
  cameraRequested = false;
  cameraRequestId += 1;
  camera?.stop();
  renderConnection('disconnected', message || 'Disconnected. Reopen the companion from the plug-in.');
  setText($('last-action'), 'Controls are disconnected. Your current sound stays in the plug-in.');
  commandButtons.forEach(button => { button.dataset.active = 'false'; });
}

async function pollState() {
  if (!connected || closed || stateRequestRunning) return;
  stateRequestRunning = true;
  const run = generation;
  try {
    const result = await request('/api/state');
    if (!connected || run !== generation || closed) return;
    applyState(result.state);
  } catch (error) {
    if (run === generation) lostConnection(error.message);
  } finally {
    stateRequestRunning = false;
    if (connected && run === generation && !closed) polling = setTimeout(pollState, 500);
  }
}

function scheduleEvents(delay = 0) {
  if (!connected || closed || sending) return;
  clearTimeout(eventTimer);
  eventTimer = setTimeout(sendNextEvent, delay);
}

async function sendNextEvent() {
  if (!connected || closed || sending) return;
  let event = commands.shift();
  while (event?.kind === 'gesture' && performance.now() - event.queuedAt > 1500) {
    setText($('last-action'), 'A delayed control was skipped. Choose the slot again.');
    event = commands.shift();
  }
  if (!event && (pendingStatus || pendingCandidate)) {
    const wait = 100 - (performance.now() - lastTelemetryAt);
    if (wait > 0) { scheduleEvents(wait); return; }
    if (pendingStatus) { event = pendingStatus; pendingStatus = null; }
    else { event = pendingCandidate; pendingCandidate = null; }
    lastTelemetryAt = performance.now();
  }
  if (!event) return;
  const run = generation;
  sending = true;
  try {
    const { queuedAt: _queuedAt, ...wireEvent } = event;
    activeEvent = request('/api/event', { ...wireEvent, seq: ++sequence });
    await activeEvent;
  } catch (error) {
    if (run === generation) lostConnection(error.message);
  } finally {
    sending = false;
    activeEvent = null;
    if (connected && run === generation) scheduleEvents();
  }
}

function enqueueCommand(command) {
  if (!connected || !Number.isInteger(command) || command < 0 || command > 5) return;
  if (commands.length >= 12) { setText($('last-action'), 'Let the current controls finish before choosing another slot.'); return; }
  commands.push({ kind: 'gesture', gesture: command, queuedAt: performance.now() });
  setText($('last-action'), command === 0 ? 'Sending Clean guitar…' : `Sending Slot ${command}…`);
  scheduleEvents();
}

function enqueueStatus(state, message) {
  if (!connected || closed) return;
  const event = { kind: 'status', state, message: String(message || '').slice(0, 240) };
  if (state === 'off' || state === 'error') {
    // Match the native stop barrier: discard controls not yet sent, then allow
    // new keyboard/button commands after the off status has been delivered.
    pendingStatus = pendingCandidate = null;
    commands.length = 0;
    commands.push(event);
  } else pendingStatus = event;
  scheduleEvents();
}

const cameraCallbacks = {
  video: $('camera-video'), canvas: $('camera-overlay'),
  onGesture: enqueueCommand,
  onStatus: ({ state, message }) => {
    const active = state === 'ready' || state === 'tracking';
    if (state === 'off' || state === 'error') cameraRequested = false;
    $('camera-placeholder').hidden = active;
    setText($('camera-placeholder').querySelector('span'), state === 'loading' ? 'Getting the camera ready…' : state === 'error' ? 'Camera unavailable' : 'Camera is off');
    $('camera-status').dataset.error = String(state === 'error');
    setText($('camera-status'), message || 'Frames stay on this computer. No recording or uploads.');
    setText($('camera-toggle'), state === 'loading' ? 'Cancel camera' : active ? 'Turn camera off' : 'Enable camera');
    $('camera-toggle').setAttribute('aria-pressed', String(active || state === 'loading'));
    if (!active) { $('gesture-badge').hidden = true; $('gesture-progress').style.width = '0%'; }
    enqueueStatus(state, message);
  },
  onProgress: ({ gesture, progress }) => {
    $('gesture-progress').style.width = `${Math.round(Math.max(0, Math.min(1, progress)) * 100)}%`;
    $('gesture-badge').hidden = gesture == null;
    setText($('gesture-badge'), gesture === 0 ? 'Closed fist · Clean' : `Slot ${gesture} · hold steady`);
    if (!connected || closed) return;
    pendingCandidate = { kind: 'candidate', gesture: gesture == null ? -1 : gesture, progress: Math.max(0, Math.min(1, progress)) };
    scheduleEvents();
  },
};

async function loadCamera() {
  if (camera) return camera;
  if (!cameraLoading) {
    cameraLoading = (async () => {
      const { createGestureCamera } = await import('/amps/playground/camera.js');
      // Camera controls are optional. A module failure must not prevent the
      // authenticated connection or the number-key/button controls from working.
      if (closed) return null;
      camera = createGestureCamera(cameraCallbacks);
      return camera;
    })();
  }
  try { return await cameraLoading; }
  finally { cameraLoading = null; }
}

$('camera-toggle').addEventListener('click', async () => {
  if (!connected || closed) return;
  const requestId = ++cameraRequestId;
  if (cameraRequested || camera?.active) {
    cameraRequested = false;
    if (camera) camera.stop();
    else cameraCallbacks.onStatus({ state: 'off', message: 'Camera off.' });
    return;
  }
  cameraRequested = true;
  cameraCallbacks.onStatus({ state: 'loading', message: 'Getting camera controls ready…' });
  try {
    const controller = await loadCamera();
    if (!controller || requestId !== cameraRequestId || !connected || closed) return;
    const started = await controller.start();
    if (requestId !== cameraRequestId) return;
    if (!started) cameraRequested = false;
    if (!connected || closed) controller.stop();
  } catch {
    if (requestId !== cameraRequestId || !connected || closed) return;
    cameraRequested = false;
    camera?.stop();
    cameraCallbacks.onStatus({ state: 'error', message: 'Camera controls could not load. Choose Enable camera to try again. Your number keys and buttons still work.' });
  }
});

commandButtons.forEach(button => button.addEventListener('click', () => enqueueCommand(Number(button.dataset.command))));

document.addEventListener('keydown', event => {
  if (!connected || !$('keyboard-enabled').checked || event.repeat || event.isComposing
    || event.altKey || event.ctrlKey || event.metaKey || event.shiftKey) return;
  if (event.target instanceof Element) {
    const input = event.target.closest('input');
    const textInput = input && !['checkbox', 'radio', 'button', 'submit', 'reset'].includes(input.type);
    if (event.target.isContentEditable || event.target.closest('textarea, select') || textInput) return;
  }
  // event.key is a digit for both top-row and NumLock-enabled keypad keys.
  // A keypad navigation key with NumLock off must retain its normal behavior.
  const command = /^[0-5]$/.test(event.key) ? Number(event.key) : -1;
  if (command < 0) return;
  event.preventDefault();
  enqueueCommand(command);
});

async function disconnect() {
  if (!connected) return;
  connected = false;
  generation += 1;
  clearTimeout(polling);
  clearTimeout(eventTimer);
  commands.length = 0;
  pendingStatus = pendingCandidate = null;
  cameraRequested = false;
  cameraRequestId += 1;
  camera?.stop();
  renderConnection('disconnected', 'Disconnected. Retry connection, or reopen the companion from the plug-in.');
  setText($('last-action'), 'Controls are disconnected.');
  try {
    if (activeEvent) await activeEvent;
    await request('/api/event', { kind: 'disconnect', seq: ++sequence }, { keepalive: true });
  } catch { /* Already revoked by the plug-in; its heartbeat expires this client. */ }
}
$('disconnect').addEventListener('click', disconnect);
$('retry-connection').addEventListener('click', () => {
  if (connected || closed || !validSession) return;
  // Reload creates a new client ID. Late requests from this page cannot revoke
  // or control that new client, and camera capture never resumes automatically.
  history.replaceState(null, '', `#session=${session}`);
  location.reload();
});

document.addEventListener('visibilitychange', () => {
  if (!document.hidden && connected) { clearTimeout(polling); pollState(); }
});
window.addEventListener('pagehide', () => { disconnect(); closed = true; cameraRequestId += 1; camera?.dispose(); });

async function connect() {
  if (!validSession) {
    renderConnection('disconnected', 'Open this companion from the Camera / keys page in your Amp Playground plug-in.');
    return;
  }
  const run = generation;
  try {
    const result = await request('/api/connect', { clientId }, { client: false });
    if (closed || run !== generation) return;
    connected = true;
    applyState(result.state);
    renderConnection('connected', 'Controlling the plug-in instance that opened this window.');
    setText($('last-action'), 'Choose a slot. Camera is optional.');
    pollState();
  } catch (error) { if (run === generation) lostConnection(error.message); }
}
renderConnection('connecting', 'Connecting to your Amp Playground instance…');
$('startup-help').hidden = true;
connect();
