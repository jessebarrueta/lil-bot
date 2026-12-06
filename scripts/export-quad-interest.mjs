#!/usr/bin/env node
import {get, list} from '@vercel/blob';
import {randomUUID} from 'node:crypto';
import {link, lstat, open, rename, unlink} from 'node:fs/promises';
import {dirname, join, resolve} from 'node:path';
import {pathToFileURL} from 'node:url';

const PREFIX = 'quad-interest/';
const MAX_RECORD_BYTES = 4096;
const TIMEOUT_MS = 30000;

class ExportError extends Error {}

function savedFields(record) {
  const email = typeof record?.email === 'string' ? record.email.trim().toLowerCase() : '';
  if (!email || email.length > 254 || !/^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(email)
      || record.product !== 'quad' || record.source !== 'amp-family'
      || record.consent !== true || typeof record.consentVersion !== 'string'
      || !record.consentVersion || record.consentVersion.length > 128
      || typeof record.createdAt !== 'string' || !Number.isFinite(Date.parse(record.createdAt))) {
    throw new ExportError('A stored interest record is invalid; the export was not published.');
  }
  return {email, consent: true, consentVersion: record.consentVersion, createdAt: record.createdAt};
}

async function readRecord(stream, signal) {
  const reader = stream.getReader();
  const chunks = [];
  let size = 0;
  let complete = false;
  const abort = () => { void reader.cancel().catch(() => {}); };
  signal.addEventListener('abort', abort, {once: true});
  try {
    while (true) {
      signal.throwIfAborted();
      const {done, value} = await reader.read();
      signal.throwIfAborted();
      if (done) { complete = true; break; }
      size += value.byteLength;
      if (size > MAX_RECORD_BYTES) throw new ExportError('A stored interest record exceeds the export limit.');
      chunks.push(Buffer.from(value));
    }
    return savedFields(JSON.parse(new TextDecoder('utf-8', {fatal: true}).decode(Buffer.concat(chunks, size))));
  } finally {
    signal.removeEventListener('abort', abort);
    if (!complete) void reader.cancel().catch(() => {});
    reader.releaseLock();
  }
}

/** Admin-only export. Dependencies can be replaced for a smoke test without real subscriber data. */
export async function exportQuadInterest({output, overwrite = false, token = process.env.BLOB_READ_WRITE_TOKEN,
  listBlobs = list, getBlob = get}) {
  if (typeof output !== 'string' || !output.trim()) throw new ExportError('An explicit --output path is required.');
  if (typeof token !== 'string' || !token.trim()) throw new ExportError('Set BLOB_READ_WRITE_TOKEN in your private environment.');
  const destination = resolve(output);
  try {
    const existing = await lstat(destination);
    if (!overwrite) throw new ExportError('The output already exists. Use --overwrite only when you intend to replace it.');
    if (!existing.isFile() || existing.isSymbolicLink()) throw new ExportError('The output must be a regular file.');
  } catch (error) {
    if (error.code !== 'ENOENT') throw error;
  }

  const temporary = join(dirname(destination), `.quad-interest-export-${randomUUID()}.tmp`);
  let file;
  let count = 0;
  const cursors = new Set();
  try {
    file = await open(temporary, 'wx', 0o600);
    await file.chmod(0o600);
    await file.write('[\n');
    let cursor;
    while (true) {
      const page = await listBlobs({token, prefix: PREFIX, limit: 100, ...(cursor ? {cursor} : {}),
        abortSignal: AbortSignal.timeout(TIMEOUT_MS)});
      if (!Array.isArray(page?.blobs) || typeof page.hasMore !== 'boolean') {
        throw new ExportError('The storage listing was incomplete; the export was not published.');
      }
      // Read one private record at a time. Large lists are streamed to disk.
      for (const blob of page.blobs) {
        if (!/^quad-interest\/[a-f0-9]{64}\.json$/.test(blob.pathname)
            || !Number.isFinite(blob.size) || blob.size > MAX_RECORD_BYTES) {
          throw new ExportError('An unexpected interest record was found; the export was not published.');
        }
        const signal = AbortSignal.timeout(TIMEOUT_MS);
        const result = await getBlob(blob.pathname, {token, access: 'private', useCache: false, abortSignal: signal});
        if (result?.statusCode !== 200 || result.blob?.pathname !== blob.pathname || !result.stream) {
          if (result?.stream) void result.stream.cancel().catch(() => {});
          throw new ExportError('A stored interest could not be read; the export was not published.');
        }
        const record = await readRecord(result.stream, signal);
        await file.write(`${count ? ',\n' : ''}  ${JSON.stringify(record)}`);
        count++;
      }
      if (!page.hasMore) break;
      if (typeof page.cursor !== 'string' || !page.cursor || cursors.has(page.cursor)) {
        throw new ExportError('The storage cursor was invalid; the export was not published.');
      }
      cursors.add(page.cursor);
      cursor = page.cursor;
    }
    await file.write('\n]\n');
    await file.sync();
    await file.close();
    file = undefined;
    if (overwrite) {
      await rename(temporary, destination);
    } else {
      // A hard link publishes the complete file and refuses an existing path,
      // including one created after the initial existence check.
      await link(temporary, destination);
    }
    return count;
  } finally {
    if (file) await file.close().catch(() => {});
    await unlink(temporary).catch(error => { if (error.code !== 'ENOENT') throw error; });
  }
}

function argumentsFor(argv) {
  const options = {overwrite: false};
  for (let i = 0; i < argv.length; i++) {
    if (argv[i] === '--output' && !options.output && argv[i + 1] && !argv[i + 1].startsWith('--')) {
      options.output = argv[++i];
    } else if (argv[i] === '--overwrite' && !options.overwrite) {
      options.overwrite = true;
    } else {
      throw new ExportError('Usage: node scripts/export-quad-interest.mjs --output PATH [--overwrite]');
    }
  }
  if (!options.output) throw new ExportError('Usage: node scripts/export-quad-interest.mjs --output PATH [--overwrite]');
  return options;
}

if (process.argv[1] && pathToFileURL(resolve(process.argv[1])).href === import.meta.url) {
  try {
    const count = await exportQuadInterest(argumentsFor(process.argv.slice(2)));
    console.log(`Exported ${count} interest record${count === 1 ? '' : 's'}.`);
  } catch (error) {
    // Provider errors may contain credentials or subscriber data. Never print them.
    console.error(error instanceof ExportError ? error.message
      : 'Export failed. Check the private Blob credentials, connection, and destination permissions.');
    process.exitCode = 1;
  }
}
