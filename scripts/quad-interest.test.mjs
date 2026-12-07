import {test} from 'node:test';
import assert from 'node:assert/strict';
import {createHmac} from 'node:crypto';
import {createInterestHandler} from '../server/quad-interest.mjs';

const env = {
  NODE_ENV: 'production', VERCEL_ENV: 'production',
  VERCEL_URL: 'lil-example-jesse-barruetas-projects.vercel.app',
  VERCEL_PROJECT_PRODUCTION_URL: 'lil-bot-jesse-barruetas-projects.vercel.app',
  BLOB_READ_WRITE_TOKEN: 'test-only-private-blob-token',
  QUAD_INTEREST_HASH_SECRET: 'test-only-hmac-secret-with-more-than-32-bytes',
};
const fixedTime = new Date('2026-12-06T06:30:00.000Z');
const body = {email: 'artist@example.com', website: '', consent: true};
const tick = () => new Promise(resolve => setImmediate(resolve));

function request(data = body, {origin = 'https://enormousbrain.com', method = 'POST', headers = {}, raw, stream, signal} = {}) {
  const h = new Headers({'Content-Type': 'application/json', ...headers});
  if (origin !== null) h.set('Origin', origin);
  const options = {method, headers: h, signal};
  if (!['GET', 'HEAD'].includes(method)) options.body = stream ?? raw ?? JSON.stringify(data);
  if (stream) options.duplex = 'half';
  return new Request('https://enormousbrain.com/lil-bot/api/quad-interest', options);
}

function fixture(overrides = {}) {
  const records = new Map();
  const calls = {put: [], get: [], logs: []};
  const put = async (path, content, options) => {
    calls.put.push({path, content, options});
    if (records.has(path)) throw new Error('Vercel Blob: existing pathname');
    records.set(path, content);
    return {pathname: path};
  };
  const get = async (path, options) => {
    calls.get.push({path, options});
    return records.has(path) ? {statusCode: 200, blob: {pathname: path}, stream: new Response(records.get(path)).body} : null;
  };
  const handler = createInterestHandler({put, get, env, now: () => fixedTime, logger: {error: (...args) => calls.logs.push(args)}, ...overrides});
  return {handler, records, calls, put, get};
}

async function expectResponse(response, status, value) {
  assert.equal(response.status, status);
  assert.equal(response.headers.get('cache-control'), 'no-store');
  assert.equal(response.headers.get('x-content-type-options'), 'nosniff');
  assert.equal(response.headers.get('access-control-allow-origin'), null);
  if (value !== undefined) assert.deepEqual(await response.json(), value);
}

test('waits for a private durable write, normalizes email, and saves only QUAD notification consent', async () => {
  let release;
  const gate = new Promise(resolve => { release = resolve; });
  const f = fixture({put: async (path, content, options) => { f.calls.put.push({path, content, options}); await gate; return {pathname: path}; }});
  let finished = false;
  const response = f.handler(request({...body, email: '  Artist+Quad@Example.COM  '})).then(value => { finished = true; return value; });
  await tick();
  assert.equal(finished, false, 'must not claim signup before storage succeeds');
  assert.equal(f.calls.put.length, 1);
  const write = f.calls.put[0];
  assert.deepEqual(JSON.parse(write.content), {
    email: 'artist+quad@example.com', product: 'quad', source: 'amp-family', createdAt: fixedTime.toISOString(), consent: true, consentVersion: 'quad-availability-v1',
  });
  const hash = createHmac('sha256', env.QUAD_INTEREST_HASH_SECRET).update('artist+quad@example.com').digest('hex');
  assert.equal(write.path, `quad-interest/${hash}.json`);
  assert(!write.path.includes('artist'));
  assert.equal(write.options.access, 'private');
  assert.equal(write.options.contentType, 'application/json');
  assert.equal(write.options.allowOverwrite, false);
  assert.equal(write.options.addRandomSuffix, false);
  assert.equal(write.options.token, env.BLOB_READ_WRITE_TOKEN);
  assert(write.options.abortSignal instanceof AbortSignal);
  release();
  await expectResponse(await response, 200, {ok: true});
  assert.equal(f.calls.logs.length, 0);
});

test('duplicates and concurrent submissions return the same response and preserve the first record', async () => {
  const f = fixture();
  const first = await f.handler(request());
  const initial = [...f.records.values()][0];
  const second = await f.handler(request({...body, email: ' ARTIST@EXAMPLE.COM '}));
  await expectResponse(first, 200, {ok: true});
  await expectResponse(second, 200, {ok: true});
  assert.equal(f.records.size, 1);
  assert.equal([...f.records.values()][0], initial);
  assert.equal(f.calls.get[0].options.access, 'private');
  assert.equal(f.calls.get[0].options.useCache, false);
  const concurrent = fixture();
  await Promise.all([1, 2, 3].map(async () => expectResponse(await concurrent.handler(request()), 200, {ok: true})));
  assert.equal(concurrent.records.size, 1);
});

test('rejects invalid emails and missing explicit consent without storage', async () => {
  const f = fixture();
  for (const email of ['', null, 42, 'not-an-email', 'a@@example.com', 'a b@example.com', '.a@example.com', 'a..b@example.com', 'a.@example.com', 'a@-example.com', 'a@example..com', 'a@localhost', 'a\r\nb@example.com', 'a'.repeat(65) + '@example.com', 'a@' + 'b'.repeat(64) + '.com']) {
    await expectResponse(await f.handler(request({...body, email})), 400, {ok: false, error: 'invalid_email'});
  }
  for (const consent of [undefined, false, 'true', 1, null]) {
    await expectResponse(await f.handler(request({...body, consent})), 400, {ok: false, error: 'consent_required'});
  }
  assert.equal(f.calls.put.length, 0);
});

test('origins are exact deployment allowlist entries, with no broad vercel.app or localhost production bypass', async () => {
  const f = fixture();
  for (const origin of [null, 'null', 'https://evil.example', 'https://enormousbrain.com.evil.example', 'https://enormousbrain.com/path', 'https://user@enormousbrain.com', 'https://unrelated.vercel.app', 'http://localhost:8768', 'http://127.0.0.1:8768']) {
    await expectResponse(await f.handler(request(body, {origin})), 403, {ok: false, error: 'origin_not_allowed'});
  }
  assert.equal(f.calls.put.length, 0);
  for (const origin of ['https://enormousbrain.com', 'https://www.enormousbrain.com', 'https://lil-bot.vercel.app', `https://${env.VERCEL_URL}`, `https://${env.VERCEL_PROJECT_PRODUCTION_URL}`]) {
    await expectResponse(await f.handler(request(body, {origin})), 200, {ok: true});
  }
  const local = fixture({env: {...env, NODE_ENV: 'development', VERCEL_ENV: 'development'}});
  await expectResponse(await local.handler(request(body, {origin: 'http://localhost:8768'})), 200, {ok: true});
});

test('does not expose a GET listing or support cross-origin preflight or non-JSON submissions', async () => {
  const f = fixture();
  for (const method of ['GET', 'HEAD', 'OPTIONS', 'PUT', 'PATCH', 'DELETE']) {
    const response = await f.handler(request(body, {method}));
    await expectResponse(response, 405, method === 'HEAD' ? undefined : {ok: false, error: 'method_not_allowed'});
    assert.equal(response.headers.get('allow'), 'POST');
    if (method === 'HEAD') assert.equal(await response.text(), '');
  }
  for (const contentType of ['text/plain', 'application/x-www-form-urlencoded', 'text/json', '']) {
    await expectResponse(await f.handler(request(body, {headers: {'Content-Type': contentType}})), 415, {ok: false, error: 'json_required'});
  }
  await expectResponse(await f.handler(request(body, {headers: {'Content-Encoding': 'gzip'}})), 415, {ok: false, error: 'encoding_not_supported'});
  assert.equal(f.calls.put.length, 0);
});

test('enforces actual streamed byte limit even without or with dishonest Content-Length', async () => {
  const f = fixture();
  await expectResponse(await f.handler(request(body, {headers: {'Content-Length': '4097'}})), 413, {ok: false, error: 'request_too_large'});
  for (const headers of [{}, {'Content-Length': '3'}]) {
    let cancelled = false;
    const chunk = new TextEncoder().encode('あ'.repeat(1000));
    const stream = new ReadableStream({start(c) { c.enqueue(chunk); c.enqueue(chunk); }, cancel() { cancelled = true; }});
    await expectResponse(await f.handler(request(body, {stream, headers})), 413, {ok: false, error: 'request_too_large'});
    assert.equal(cancelled, true);
  }
  assert.equal(f.calls.put.length, 0);
});

test('rejects malformed JSON, nonobjects, invalid UTF-8 and unexpected fields', async () => {
  const f = fixture();
  for (const raw of ['', '{', 'null', '[]', 'true', '42', '"email"', JSON.stringify({...body, admin: true}), JSON.stringify({...body, website: null}), new Uint8Array([0xff, 0xfe])]) {
    await expectResponse(await f.handler(request(body, {raw})), 400, {ok: false, error: 'invalid_request'});
  }
  assert.equal(f.calls.put.length, 0);
});

test('honeypot submissions store no fields and do not touch storage', async () => {
  const f = fixture();
  await expectResponse(await f.handler(request({...body, website: 'https://automated.example'})), 200, {ok: true});
  assert.equal(f.calls.put.length, 0);
  assert.equal(f.calls.get.length, 0);
});

test('missing or weak private configuration fails closed', async () => {
  for (const missing of [{QUAD_INTEREST_HASH_SECRET: undefined}, {QUAD_INTEREST_HASH_SECRET: 'short'}, {BLOB_READ_WRITE_TOKEN: undefined}]) {
    const f = fixture({env: {...env, ...missing}});
    await expectResponse(await f.handler(request()), 503, {ok: false, error: 'signup_unavailable'});
    assert.equal(f.calls.put.length, 0);
    assert.deepEqual(f.calls.logs, [['QUAD interest signup unavailable', {reason: 'configuration'}]]);
  }
});

test('OIDC-linked stores work without a static token', async () => {
  const f = fixture({env: {...env, BLOB_READ_WRITE_TOKEN: undefined, BLOB_STORE_ID: 'store_test'}});
  await expectResponse(await f.handler(request()), 200, {ok: true});
  assert.equal(f.calls.put[0].options.storeId, 'store_test');
  assert(!('token' in f.calls.put[0].options));
});

test('storage failures never become a false success or disclose data in response or logs', async () => {
  const secretError = new Error(`failed email artist@example.com token ${env.BLOB_READ_WRITE_TOKEN}`);
  for (const get of [async () => null, async () => { throw secretError; }, async path => ({statusCode: 200, blob: {pathname: path}, stream: new Response(JSON.stringify({...body, product: 'quad', source: 'amp-family', consentVersion: 'quad-availability-v1', createdAt: fixedTime.toISOString(), email: 'someone-else@example.com'})).body})]) {
    const f = fixture({put: async () => { throw secretError; }, get});
    const response = await f.handler(request());
    const text = await response.text();
    assert.equal(response.status, 503);
    assert.deepEqual(JSON.parse(text), {ok: false, error: 'signup_unavailable'});
    assert.equal(response.headers.get('retry-after'), '30');
    const visible = text + JSON.stringify(f.calls.logs);
    assert(!visible.includes('artist@example.com'));
    assert(!visible.includes(env.BLOB_READ_WRITE_TOKEN));
    assert.deepEqual(f.calls.logs, [['QUAD interest signup unavailable', {reason: 'storage'}]]);
  }
});

test('a successful-looking storage response without the expected path is not accepted', async () => {
  const f = fixture({put: async () => undefined});
  await expectResponse(await f.handler(request()), 503, {ok: false, error: 'signup_unavailable'});
});

test('bounds stalled storage, aborts the SDK request, and returns a retryable failure', async () => {
  let storageSignal;
  const f = fixture({timeoutMs: 15, put: async (_path, _body, options) => { storageSignal = options.abortSignal; await new Promise(() => {}); }});
  await expectResponse(await f.handler(request()), 503, {ok: false, error: 'signup_unavailable'});
  assert.equal(storageSignal.aborted, true);
  assert.equal(f.calls.get.length, 0);
});

test('bounds an unfinished request body and honors a disconnected request', async () => {
  let cancelled = false;
  const stream = new ReadableStream({cancel() { cancelled = true; }});
  const f = fixture({timeoutMs: 15});
  await expectResponse(await f.handler(request(body, {stream})), 503, {ok: false, error: 'signup_unavailable'});
  assert.equal(cancelled, true);
  assert.equal(f.calls.put.length, 0);
  const controller = new AbortController();
  controller.abort();
  await expectResponse(await f.handler(request(body, {signal: controller.signal})), 503, {ok: false, error: 'signup_unavailable'});
  assert.equal(f.calls.put.length, 0);
});

test('Vercel route exports executable Web API handlers backed by the pinned SDK', async () => {
  const route = await import('../api/quad-interest.js');
  assert.equal(typeof route.POST, 'function');
  await expectResponse(await route.GET(request(body, {method: 'GET'})), 405, {ok: false, error: 'method_not_allowed'});
});
