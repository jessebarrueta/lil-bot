// Runs the actual companion controller with a small DOM/camera/transport boundary.
// These tests exercise control routing and disconnect safety; they do not claim
// to validate physical webcam permissions or MediaPipe landmark recognition.
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { webcrypto } from 'node:crypto';
import vm from 'node:vm';

const source = (await readFile(new URL('./app.js', import.meta.url), 'utf8'))
  .replace("await import('/amps/playground/camera.js')", 'await globalThis.loadCameraModule()');
const html = await readFile(new URL('./index.html', import.meta.url), 'utf8');

function deferred() {
  let resolve;
  const promise = new Promise(done => { resolve = done; });
  return { promise, resolve };
}

async function settle() { for (let i = 0; i < 20; i += 1) await Promise.resolve(); }

async function harness({ validSession = true, hash = null, holdState = null, holdConnect = null,
  connectStatus = 200, connectError = null, moduleError = null, holdModule = null } = {}) {
  class Element {
    constructor() {
      this.listeners = new Map(); this.dataset = {}; this.style = {}; this.textContent = '';
      this.disabled = false; this.checked = true; this.hidden = false; this.isContentEditable = false;
    }
    addEventListener(type, handler) { this.listeners.set(type, [...(this.listeners.get(type) || []), handler]); }
    async dispatch(type, fields = {}) {
      const event = { target: this, preventDefault() { this.defaultPrevented = true; }, ...fields };
      await Promise.all((this.listeners.get(type) || []).map(handler => handler(event)));
      return event;
    }
    setAttribute(key, value) { this[key] = value; }
    querySelector() { return this.child ||= new Element(); }
    closest() { return this.editing ? this : null; }
  }
  const elements = new Map([...html.matchAll(/\bid="([^"]+)"/g)].map(match => [match[1], new Element()]));
  const buttons = [1, 2, 3, 4, 5, 0].map(command => {
    const button = new Element(); button.dataset.command = String(command); return button;
  });
  const document = new Element(); document.hidden = false;
  document.getElementById = id => elements.get(id);
  document.querySelectorAll = () => buttons;
  const window = new Element();
  const reloads = [], historyChanges = [];
  const location = {
    hash: hash ?? (validSession ? `#session=${'a'.repeat(64)}` : ''), pathname: '/', search: '',
    reload() { reloads.push(this.hash); window.dispatch('pagehide'); },
  };
  const history = {
    replaceState(_state, _title, path) {
      historyChanges.push(path);
      const url = new URL(path, `http://127.0.0.1:12345${location.pathname}${location.search}${location.hash}`);
      location.hash = url.hash; location.pathname = url.pathname; location.search = url.search;
    },
  };
  let now = 0, nextTimer = 0;
  const timers = new Map();
  const clock = {
    jump(ms) { now += ms; },
    async advance(ms = 0) {
      const target = now + ms;
      for (let count = 0; count < 1000; count += 1) {
        await settle();
        const next = [...timers].filter(([, value]) => value.at <= target).sort((a, b) => a[1].at - b[1].at)[0];
        if (!next) { now = target; await settle(); return; }
        timers.delete(next[0]); now = Math.max(now, next[1].at); next[1].callback();
      }
      throw new Error('Timer loop failed to settle');
    },
  };
  const requests = [];
  const state = { enabled: true, connected: true, cameraState: 'off', candidate: -1, progress: 0, lastCommand: -1, commandSerial: 0 };
  let activePosts = 0, maximumPosts = 0, nextEvent = null, cameraCallbacks, moduleLoads = 0;
  const camera = {
    active: false, starts: 0, stops: 0,
    async start() {
      this.starts += 1; this.active = true;
      cameraCallbacks.onStatus({ state: 'ready', message: 'Camera ready.' });
      return true;
    },
    stop() {
      this.stops += 1; this.active = false;
      cameraCallbacks.onProgress({ gesture: null, progress: 0 });
      cameraCallbacks.onStatus({ state: 'off', message: 'Camera off.' });
    },
    dispose() { this.stop(); },
  };
  const context = vm.createContext({
    document, window, Element, console, URLSearchParams, AbortController, crypto: webcrypto,
    location, history,
    performance: { now: () => now },
    setTimeout(callback, delay = 0) { const id = ++nextTimer; timers.set(id, { callback, at: now + delay }); return id; },
    clearTimeout(id) { timers.delete(id); },
    async loadCameraModule() {
      moduleLoads += 1;
      if (holdModule) await holdModule.promise;
      if (moduleError) throw moduleError;
      return { createGestureCamera(callbacks) { cameraCallbacks = callbacks; return camera; } };
    },
    async fetch(path, options) {
      const body = options.body === undefined ? undefined : JSON.parse(options.body);
      requests.push({ path, ...options, body });
      if (options.method === 'POST') { activePosts += 1; maximumPosts = Math.max(maximumPosts, activePosts); }
      try {
        let status = path === '/api/connect' ? connectStatus : 200;
        if (path === '/api/connect' && connectError) throw connectError;
        if (path === '/api/connect' && holdConnect) {
          const held = holdConnect; holdConnect = null;
          let abort;
          try {
            status = await Promise.race([held.promise, new Promise((_resolve, reject) => {
              abort = () => reject(Object.assign(new Error('Aborted'), { name: 'AbortError' }));
              options.signal.addEventListener('abort', abort, { once: true });
            })]);
          } finally { options.signal.removeEventListener('abort', abort); }
        }
        if (path === '/api/state' && holdState) { const held = holdState; holdState = null; status = await held.promise; }
        if (path === '/api/event' && nextEvent) { const held = nextEvent; nextEvent = null; status = await held.promise; }
        if (status === 200 && body?.kind === 'gesture') { state.lastCommand = body.gesture; state.commandSerial += 1; }
        return { ok: status === 200, status, json: async () => ({ ok: status === 200, state: { ...state } }) };
      } finally { if (options.method === 'POST') activePosts -= 1; }
    },
  });
  vm.runInContext(source, context, { filename: 'companion/app.js' });
  await settle();
  return {
    elements, buttons, document, window, Element, camera, state, requests, clock, location, reloads, historyChanges,
    get callbacks() { return cameraCallbacks; },
    get moduleLoads() { return moduleLoads; },
    allowCameraModule() { moduleError = null; },
    get maximumPosts() { return maximumPosts; },
    holdNextEvent() { nextEvent = deferred(); return nextEvent; },
    events() { return requests.filter(request => request.path === '/api/event').map(request => request.body); },
    async key(key, code = `Digit${key}`, fields = {}) {
      const event = await document.dispatch('keydown', { key, code, ...fields });
      await clock.advance(); return event;
    },
    async click(command) { await buttons.find(button => button.dataset.command === String(command)).dispatch('click'); },
  };
}

test('connects with the scoped session and never starts the camera automatically', async () => {
  const h = await harness();
  assert.equal(h.camera.starts, 0);
  assert.equal(h.moduleLoads, 0, 'optional camera code must not block the connection');
  assert.equal(h.elements.get('camera-toggle').disabled, false);
  assert.equal(h.elements.get('retry-connection').hidden, true);
  assert.equal(h.location.hash, '', 'the launch token should leave the visible URL after boot');
  assert.equal(h.elements.get('connection-badge').textContent, 'Connected');
  assert.ok(h.buttons.every(button => !button.disabled));
  const connect = h.requests.find(request => request.path === '/api/connect');
  assert.equal(connect.headers.Authorization, `Bearer ${'a'.repeat(64)}`);
  assert.match(connect.body.clientId, /^[a-f0-9]{32}$/);
  assert.equal(connect.headers['X-Amp-Client'], undefined);
  const heartbeat = h.requests.find(request => request.path === '/api/state');
  assert.equal(heartbeat.headers['X-Amp-Client'], connect.body.clientId);
});

test('canonical and legacy JUCE-encoded session fragments connect without enabling capture', async () => {
  const token = '0123456789abcdef'.repeat(4);
  for (const delimiter of ['=', '%3D', '%3d']) {
    const h = await harness({ hash: `#session${delimiter}${token}` });
    assert.equal(h.elements.get('connection-badge').textContent, 'Connected');
    assert.equal(h.elements.get('camera-toggle').disabled, false);
    assert.equal(h.requests[0].headers.Authorization, `Bearer ${token}`);
    assert.equal(h.location.hash, '');
    assert.equal(h.location.search, '');
    assert.equal(h.camera.starts, 0);
    assert.equal(h.moduleLoads, 0);
    await h.elements.get('disconnect').dispatch('click');
    await h.elements.get('retry-connection').dispatch('click');
    assert.deepEqual(h.reloads, [`#session=${token}`], 'retry must use the canonical fragment');
    assert.ok(h.requests.every(request => !request.path.includes(token)));
  }
});

test('malformed, ambiguous and multiply encoded session fragments make no connection requests', async () => {
  const token = 'a'.repeat(64);
  const malformed = [
    '', '#session=', `#session=${'a'.repeat(63)}`, `#session=${'a'.repeat(65)}`,
    `#session=${'g'.repeat(64)}`, `#session=${token}&extra=1`, `#session=${token}&session=${token}`,
    `#other=1&session=${token}`, `#session%253D${token}`, `#session%3${token}`,
    `#session%3D${token}%26extra%3D1`, `#session=%61${'a'.repeat(63)}`,
    `#session%3D${token}%`, `#session%3D${token}\n`, `#SESSION=${token}`,
  ];
  for (const hash of malformed) {
    const h = await harness({ hash });
    assert.equal(h.requests.length, 0);
    assert.equal(h.elements.get('connection-badge').textContent, 'Disconnected');
    assert.equal(h.elements.get('camera-toggle').disabled, true);
    assert.equal(h.elements.get('retry-connection').hidden, true);
    assert.match(h.elements.get('connection-status').textContent, /Open this companion from/);
    assert.equal(h.camera.starts, 0);
    assert.equal(h.moduleLoads, 0);
  }
});

test('routes top-row and numpad 0–5 while rejecting repeat, modifiers and editable targets', async () => {
  const h = await harness();
  for (let command = 0; command <= 5; command += 1) await h.key(String(command));
  for (let command = 0; command <= 5; command += 1) await h.key(String(command), `Numpad${command}`);
  assert.deepEqual(h.events().filter(event => event.kind === 'gesture').map(event => event.gesture), [0, 1, 2, 3, 4, 5, 0, 1, 2, 3, 4, 5]);
  const before = h.events().length;
  for (const modifier of ['shiftKey', 'ctrlKey', 'altKey', 'metaKey']) await h.key('1', 'Digit1', { [modifier]: true });
  await h.key('1', 'Digit1', { repeat: true });
  await h.key('1', 'Digit1', { isComposing: true });
  await h.key('End', 'Numpad1');
  const input = new h.Element(); input.editing = true;
  await h.key('2', 'Digit2', { target: input });
  const editable = new h.Element(); editable.isContentEditable = true;
  await h.key('3', 'Digit3', { target: editable });
  h.elements.get('keyboard-enabled').checked = false;
  await h.key('4');
  assert.equal(h.events().length, before);
  const checkbox = h.elements.get('keyboard-enabled');
  checkbox.checked = true; checkbox.type = 'checkbox';
  checkbox.closest = selector => selector === 'input' ? checkbox : null;
  await h.key('2', 'Digit2', { target: checkbox });
  assert.equal(h.events().at(-1).gesture, 2, 're-enabling shortcuts must work while their checkbox has focus');
});

test('serializes accepted controls and coalesces a candidate flood', async () => {
  const h = await harness();
  await h.elements.get('camera-toggle').dispatch('click');
  await h.clock.advance(100);
  const startingEvents = h.events().length;
  const held = h.holdNextEvent();
  await h.click(1); await h.clock.advance();
  await h.click(2); await h.click(3);
  for (let i = 0; i < 1000; i += 1) h.callbacks.onProgress({ gesture: 5, progress: i / 1000 });
  await h.clock.advance(250);
  assert.equal(h.events().length, startingEvents + 1);
  held.resolve(200); await settle(); await h.clock.advance();
  assert.deepEqual(h.events().filter(event => event.kind === 'gesture').map(event => event.gesture), [1, 2, 3]);
  const candidates = h.events().filter(event => event.kind === 'candidate');
  assert.equal(candidates.length, 1);
  assert.equal(candidates[0].gesture, 5);
  assert.equal(candidates[0].progress, .999);
  assert.equal(h.maximumPosts, 1);
  assert.deepEqual(h.events().map(event => event.seq), [1, 2, 3, 4, 5]);
  assert.ok(h.events().every(event => !('queuedAt' in event)));
});

test('discards an old gesture after a browser main-thread stall', async () => {
  const h = await harness();
  await h.click(4);
  h.clock.jump(1601);
  await h.clock.advance();
  assert.equal(h.events().filter(event => event.kind === 'gesture').length, 0);
  assert.match(h.elements.get('last-action').textContent, /delayed control was skipped/);
});

test('camera permission remains opt-in and auth failure stops capture and queued controls', async () => {
  const h = await harness();
  await h.elements.get('camera-toggle').dispatch('click');
  assert.equal(h.camera.starts, 1);
  assert.equal(h.camera.active, true);
  const held = h.holdNextEvent();
  await h.click(1); await h.clock.advance();
  await h.click(2);
  h.callbacks.onProgress({ gesture: 4, progress: .8 });
  held.resolve(401); await settle(); await h.clock.advance(5000);
  assert.equal(h.camera.active, false);
  assert.ok(h.camera.stops > 0);
  assert.ok(h.buttons.every(button => button.disabled));
  assert.equal(h.elements.get('connection-badge').textContent, 'Disconnected');
  assert.equal(h.events().filter(event => event.kind === 'gesture' && event.gesture === 2).length, 0);
  assert.equal(h.events().filter(event => event.kind === 'candidate').length, 0);
});

test('disconnect stops the camera promptly and waits for an in-flight POST before revocation', async () => {
  const h = await harness();
  await h.elements.get('camera-toggle').dispatch('click');
  const held = h.holdNextEvent();
  await h.click(1); await h.clock.advance();
  const stopped = h.elements.get('disconnect').dispatch('click');
  assert.equal(h.camera.active, false);
  assert.equal(h.events().length, 1);
  held.resolve(200); await stopped; await h.clock.advance();
  assert.deepEqual(h.events().map(event => event.kind), ['gesture', 'disconnect']);
  assert.equal(h.maximumPosts, 1);
});

test('turning camera off drops queued controls but permits new keyboard commands', async () => {
  const h = await harness();
  await h.elements.get('camera-toggle').dispatch('click');
  const held = h.holdNextEvent();
  await h.click(1); await h.clock.advance();
  await h.click(2);
  await h.elements.get('camera-toggle').dispatch('click');
  assert.equal(h.camera.active, false);
  await h.key('3');
  held.resolve(200); await settle(); await h.clock.advance();
  assert.deepEqual(h.events().map(event => event.kind), ['gesture', 'status', 'gesture']);
  assert.equal(h.events()[1].state, 'off');
  assert.deepEqual(h.events().filter(event => event.kind === 'gesture').map(event => event.gesture), [1, 3]);
  assert.equal(h.maximumPosts, 1);
});

test('visibility callbacks cannot create overlapping heartbeat loops', async () => {
  const held = deferred();
  const h = await harness({ holdState: held });
  for (let i = 0; i < 5; i += 1) await h.document.dispatch('visibilitychange');
  assert.equal(h.requests.filter(request => request.path === '/api/state').length, 1);
  held.resolve(200); await settle(); await h.clock.advance(500);
  assert.equal(h.requests.filter(request => request.path === '/api/state').length, 2);
});

test('a page without a launch token offers instructions and makes no requests', async () => {
  const h = await harness({ validSession: false });
  assert.equal(h.requests.length, 0);
  assert.equal(h.camera.starts, 0);
  assert.ok(h.buttons.every(button => button.disabled));
  assert.match(h.elements.get('connection-status').textContent, /Open this companion from/);
  assert.equal(h.elements.get('retry-connection').hidden, true);
  assert.equal(h.moduleLoads, 0);
});

test('a failed handshake explains the disabled camera and offers an authenticated fresh-page retry', async () => {
  const h = await harness({ connectError: Object.assign(new Error('Network failed'), { name: 'TypeError' }) });
  assert.equal(h.elements.get('connection-badge').textContent, 'Disconnected');
  assert.equal(h.elements.get('camera-toggle').disabled, true);
  assert.equal(h.elements.get('retry-connection').hidden, false);
  assert.match(h.elements.get('connection-status').textContent, /Could not reach the local plug-in/);
  assert.match(h.elements.get('camera-status').textContent, /plug-in is disconnected/);
  assert.equal(h.location.hash, '');
  await h.elements.get('retry-connection').dispatch('click');
  assert.deepEqual(h.reloads, [`#session=${'a'.repeat(64)}`]);
  assert.equal(h.location.search, '', 'the token must never enter a query string');
  const fresh = await harness({ hash: h.reloads[0] });
  assert.equal(fresh.elements.get('connection-badge').textContent, 'Connected');
  assert.equal(fresh.location.hash, '');
  assert.notEqual(fresh.requests[0].body.clientId, h.requests[0].body.clientId);
  assert.equal(fresh.requests[0].headers.Authorization, h.requests[0].headers.Authorization);
  assert.equal(fresh.camera.starts, 0);
  assert.equal(fresh.moduleLoads, 0);
  assert.ok([...h.requests, ...fresh.requests].every(request => !request.path.includes('session')));
});

test('a timed-out handshake stays disconnected when its late result arrives', async () => {
  const held = deferred();
  const h = await harness({ holdConnect: held });
  assert.equal(h.elements.get('camera-toggle').disabled, true);
  assert.equal(h.elements.get('retry-connection').hidden, true);
  assert.match(h.elements.get('camera-status').textContent, /Waiting for the plug-in connection/);
  await h.clock.advance(2501);
  assert.equal(h.elements.get('connection-badge').textContent, 'Disconnected');
  assert.match(h.elements.get('connection-status').textContent, /did not respond in time/);
  assert.equal(h.elements.get('retry-connection').hidden, false);
  held.resolve(200); await settle();
  assert.equal(h.elements.get('connection-badge').textContent, 'Disconnected');
  assert.equal(h.camera.starts, 0);
});

test('a handshake completing after page exit cannot enable abandoned controls', async () => {
  const held = deferred();
  const h = await harness({ holdConnect: held });
  await h.window.dispatch('pagehide');
  held.resolve(200); await settle();
  assert.equal(h.elements.get('camera-toggle').disabled, true);
  assert.ok(h.buttons.every(button => button.disabled));
  assert.equal(h.requests.filter(request => request.path === '/api/state').length, 0);
  assert.equal(h.camera.starts, 0);
});

test('an expired launch session remains blocked and tells the user to reopen from the plug-in', async () => {
  const h = await harness({ connectStatus: 401 });
  await h.elements.get('camera-toggle').dispatch('click');
  assert.match(h.elements.get('connection-status').textContent, /session has expired.*Reopen/);
  assert.ok(h.buttons.every(button => button.disabled));
  assert.equal(h.camera.starts, 0);
  assert.equal(h.moduleLoads, 0);
});

test('a camera module failure leaves authenticated buttons and keys usable', async () => {
  const h = await harness({ moduleError: new Error('Camera module unavailable') });
  assert.equal(h.elements.get('connection-badge').textContent, 'Connected');
  await h.elements.get('camera-toggle').dispatch('click');
  assert.match(h.elements.get('camera-status').textContent, /Camera controls could not load/);
  assert.equal(h.elements.get('camera-toggle').disabled, false);
  assert.equal(h.camera.starts, 0);
  await h.key('3');
  assert.deepEqual(h.events().filter(event => event.kind === 'gesture').map(event => event.gesture), [3]);
  assert.equal(h.elements.get('connection-badge').textContent, 'Connected');
  h.allowCameraModule();
  await h.elements.get('camera-toggle').dispatch('click');
  assert.equal(h.camera.starts, 1);
  assert.equal(h.moduleLoads, 2);
});

test('cancelling a pending camera module load never starts capture later', async () => {
  const held = deferred();
  const h = await harness({ holdModule: held });
  const starting = h.elements.get('camera-toggle').dispatch('click');
  await settle();
  assert.equal(h.elements.get('camera-toggle').textContent, 'Cancel camera');
  await h.elements.get('camera-toggle').dispatch('click');
  held.resolve(); await starting;
  assert.equal(h.camera.starts, 0);
  assert.equal(h.elements.get('camera-toggle').textContent, 'Enable camera');
});

test('rapid cancel and re-enable starts only the current camera request', async () => {
  const held = deferred();
  const h = await harness({ holdModule: held });
  const first = h.elements.get('camera-toggle').dispatch('click');
  await settle();
  await h.elements.get('camera-toggle').dispatch('click');
  const second = h.elements.get('camera-toggle').dispatch('click');
  held.resolve(); await Promise.all([first, second]);
  assert.equal(h.camera.starts, 1);
  assert.equal(h.moduleLoads, 1);
  assert.equal(h.elements.get('camera-toggle').textContent, 'Turn camera off');
});

test('leaving the companion while camera code loads prevents late capture', async () => {
  const held = deferred();
  const h = await harness({ holdModule: held });
  const starting = h.elements.get('camera-toggle').dispatch('click');
  await settle();
  await h.window.dispatch('pagehide');
  held.resolve(); await starting;
  assert.equal(h.camera.starts, 0);
  assert.equal(h.callbacks, undefined, 'an abandoned page must not create camera controls');
});

test('static startup help is available even when the app module cannot run', () => {
  assert.match(html, /id="startup-help"[^>]*>If the controls stay dimmed/);
  assert.doesNotMatch(html, /id="startup-help"[^>]*\bhidden\b/);
  assert.match(html, /<noscript>[\s\S]*JavaScript is disabled/);
});
