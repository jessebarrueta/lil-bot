import { mkdir, readFile, rename, rm, writeFile } from 'node:fs/promises';
import { createHash } from 'node:crypto';
import { gunzipSync } from 'node:zlib';

// Build-time asset preparation only: no installation, network or server runtime.
// MediaPipe 1.2.3 is stored losslessly compressed in Git, then served unchanged
// from its original same-origin URL after this verified unpack step.
const EXPECTED_BYTES = 14_665_716;
const EXPECTED_SHA256 = '225bc06c0f51a9cf31fea0e9e0b0243e9e01fb5ef332cc1a7fa6656dbdfdaabf';
const root = new URL('../', import.meta.url);
const source = new URL('vendor-cache/mediapipe/vision_wasm_internal.wasm.gz', root);
const directory = new URL('dist/vendor/mediapipe/wasm/', root);
const destination = new URL('vision_wasm_internal.wasm', directory);
const sha256 = data => createHash('sha256').update(data).digest('hex');

const unpacked = gunzipSync(await readFile(source), { maxOutputLength: EXPECTED_BYTES });
if (unpacked.length !== EXPECTED_BYTES || sha256(unpacked) !== EXPECTED_SHA256) {
  throw new Error('MediaPipe WASM integrity check failed; the runtime file was not changed.');
}

let current;
try { current = await readFile(destination); } catch (error) {
  if (error.code !== 'ENOENT') throw error;
}
if (current?.length === EXPECTED_BYTES && sha256(current) === EXPECTED_SHA256) {
  console.log('MediaPipe WASM verified; runtime is already prepared.');
} else {
  await mkdir(directory, { recursive: true });
  const temporary = new URL(`vision_wasm_internal.wasm.${process.pid}.tmp`, directory);
  try {
    await writeFile(temporary, unpacked);
    await rename(temporary, destination);
  } finally {
    await rm(temporary, { force: true });
  }
  console.log(`Prepared verified MediaPipe WASM (${EXPECTED_BYTES} bytes).`);
}
