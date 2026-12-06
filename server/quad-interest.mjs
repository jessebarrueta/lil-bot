import {createHmac} from 'node:crypto';

const MAX_BODY_BYTES = 4096;
const CONSENT_VERSION = 'quad-availability-v1';
const ALLOWED_ORIGINS = [
  'https://enormousbrain.com',
  'https://www.enormousbrain.com',
  'https://lil-bot.vercel.app',
];
const RESPONSE_HEADERS = {
  'Cache-Control': 'no-store',
  'X-Content-Type-Options': 'nosniff',
  'X-Robots-Tag': 'noindex, nofollow',
};

class InputError extends Error {
  constructor(status, code) { super(code); this.status = status; this.code = code; }
}

function json(status, body, extraHeaders = {}) {
  return Response.json(body, {status, headers: {...RESPONSE_HEADERS, ...extraHeaders}});
}

function allowedOrigin(request, env) {
  const value = request.headers.get('origin');
  if (!value || value === 'null') return false;
  let origin;
  try {
    const parsed = new URL(value);
    // An Origin is only scheme + host + port, never credentials or a path.
    if (parsed.origin !== value) return false;
    origin = parsed.origin;
  } catch { return false; }
  if (ALLOWED_ORIGINS.includes(origin)) return true;
  for (const host of [env.VERCEL_URL, env.VERCEL_PROJECT_PRODUCTION_URL]) {
    // These values come from deployment configuration, not request headers.
    if (typeof host === 'string' && /^[a-z0-9.-]+\.vercel\.app$/i.test(host)
        && origin === `https://${host.toLowerCase()}`) return true;
  }
  if (env.NODE_ENV === 'development' && env.VERCEL_ENV !== 'production') {
    const url = new URL(origin);
    return url.protocol === 'http:' && ['localhost', '127.0.0.1', '[::1]'].includes(url.hostname);
  }
  return false;
}

function normalizedEmail(value) {
  if (typeof value !== 'string') return null;
  const email = value.trim().toLowerCase();
  if (email.length > 254 || !/^[\x21-\x7e]+$/.test(email)) return null;
  const parts = email.split('@');
  if (parts.length !== 2) return null;
  const [local, domain] = parts;
  if (!local || local.length > 64 || local.startsWith('.') || local.endsWith('.') || local.includes('..')) return null;
  if (!/^[a-z0-9.!#$%&'*+/=?^_`{|}~-]+$/.test(local)) return null;
  if (!/^(?:[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\.)+[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?$/.test(domain)) return null;
  return email;
}

function untilAborted(promise, signal) {
  if (signal.aborted) {
    void Promise.resolve(promise).catch(() => {});
    return Promise.reject(signal.reason);
  }
  return new Promise((resolve, reject) => {
    const onAbort = () => { signal.removeEventListener('abort', onAbort); reject(signal.reason); };
    signal.addEventListener('abort', onAbort, {once: true});
    Promise.resolve(promise).then(
      value => { signal.removeEventListener('abort', onAbort); resolve(value); },
      error => { signal.removeEventListener('abort', onAbort); reject(error); },
    );
  });
}

async function readJson(stream, signal) {
  if (!stream) throw new InputError(400, 'invalid_request');
  const reader = stream.getReader();
  const chunks = [];
  let size = 0;
  let complete = false;
  try {
    while (true) {
      const {done, value} = await untilAborted(reader.read(), signal);
      if (done) { complete = true; break; }
      size += value.byteLength;
      if (size > MAX_BODY_BYTES) throw new InputError(413, 'request_too_large');
      chunks.push(Buffer.from(value));
    }
    try {
      const text = new TextDecoder('utf-8', {fatal: true}).decode(Buffer.concat(chunks, size));
      return JSON.parse(text);
    } catch { throw new InputError(400, 'invalid_request'); }
  } finally {
    if (!complete) void reader.cancel().catch(() => {});
    reader.releaseLock();
  }
}

function isSavedInterest(value, email) {
  return value && value.email === email && value.product === 'quad'
    && value.source === 'amp-family' && value.consent === true
    && value.consentVersion === CONSENT_VERSION
    && typeof value.createdAt === 'string' && Number.isFinite(Date.parse(value.createdAt));
}

/** The storage dependencies are injected so failure cases can be tested without real subscriber data. */
export function createInterestHandler({put, get, env = process.env, now = () => new Date(), logger = console, timeoutMs = 12000}) {
  return async function handleInterest(request) {
    if (request.method !== 'POST') {
      if (request.method === 'HEAD') return new Response(null, {status: 405, headers: {...RESPONSE_HEADERS, Allow: 'POST'}});
      return json(405, {ok: false, error: 'method_not_allowed'}, {Allow: 'POST'});
    }
    if (!allowedOrigin(request, env)) return json(403, {ok: false, error: 'origin_not_allowed'});
    if (request.headers.get('content-type')?.split(';')[0].trim().toLowerCase() !== 'application/json') {
      return json(415, {ok: false, error: 'json_required'});
    }
    const encoding = request.headers.get('content-encoding');
    if (encoding && encoding.toLowerCase() !== 'identity') return json(415, {ok: false, error: 'encoding_not_supported'});
    const length = request.headers.get('content-length');
    if (length !== null && (!/^\d+$/.test(length) || Number(length) > MAX_BODY_BYTES)) {
      return json(413, {ok: false, error: 'request_too_large'});
    }

    const controller = new AbortController();
    const timer = setTimeout(() => controller.abort(new Error('request_timeout')), timeoutMs);
    const signal = AbortSignal.any([controller.signal, request.signal]);
    try {
      const body = await readJson(request.body, signal);
      if (!body || Array.isArray(body) || typeof body !== 'object'
          || Object.keys(body).some(key => !['email', 'website', 'consent'].includes(key))
          || (body.website !== undefined && typeof body.website !== 'string')) {
        throw new InputError(400, 'invalid_request');
      }
      // A trap for automated form fillers: do not store any submitted fields.
      if (body.website?.trim()) return json(200, {ok: true});
      if (body.consent !== true) throw new InputError(400, 'consent_required');
      const email = normalizedEmail(body.email);
      if (!email) throw new InputError(400, 'invalid_email');

      const secret = env.QUAD_INTEREST_HASH_SECRET;
      if (typeof secret !== 'string' || Buffer.byteLength(secret) < 32
          || (!env.BLOB_READ_WRITE_TOKEN && !env.BLOB_STORE_ID)) {
        logger.error('QUAD interest signup unavailable', {reason: 'configuration'});
        return json(503, {ok: false, error: 'signup_unavailable'}, {'Retry-After': '30'});
      }
      const key = createHmac('sha256', secret).update(email).digest('hex');
      const pathname = `quad-interest/${key}.json`;
      const credentials = env.BLOB_READ_WRITE_TOKEN ? {token: env.BLOB_READ_WRITE_TOKEN} : {storeId: env.BLOB_STORE_ID};
      const record = {email, product: 'quad', source: 'amp-family', createdAt: now().toISOString(), consent: true, consentVersion: CONSENT_VERSION};
      try {
        const result = await untilAborted(put(pathname, JSON.stringify(record) + '\n', {
          ...credentials,
          access: 'private',
          contentType: 'application/json',
          addRandomSuffix: false,
          allowOverwrite: false,
          abortSignal: signal,
        }), signal);
        if (result?.pathname !== pathname) throw new Error('storage_not_confirmed');
      } catch (error) {
        if (signal.aborted) throw error;
        // Blob 2.9 reports existing paths as a generic BlobError. Verify the
        // private, uncached record instead of guessing from an error message.
        let existing;
        try {
          existing = await untilAborted(get(pathname, {...credentials, access: 'private', useCache: false, abortSignal: signal}), signal);
          if (existing?.statusCode === 200 && existing.blob?.pathname === pathname) {
            const saved = await readJson(existing.stream, signal);
            if (isSavedInterest(saved, email)) return json(200, {ok: true});
          }
        } catch { /* A failed read is not evidence of a saved signup. */ }
        if (existing?.stream && !existing.stream.locked) void existing.stream.cancel().catch(() => {});
        throw new Error('storage_not_confirmed');
      }
      return json(200, {ok: true});
    } catch (error) {
      if (error instanceof InputError) return json(error.status, {ok: false, error: error.code});
      // Provider errors can contain credentials or subscriber data. Log only a
      // fixed category; never the original message, body, address, or pathname.
      logger.error('QUAD interest signup unavailable', {reason: signal.aborted ? 'timeout_or_disconnect' : 'storage'});
      return json(503, {ok: false, error: 'signup_unavailable'}, {'Retry-After': '30'});
    } finally { clearTimeout(timer); }
  };
}
