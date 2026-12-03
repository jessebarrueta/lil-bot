import { copyFile, mkdir, readFile, writeFile } from 'node:fs/promises';
import { createHash } from 'node:crypto';
import { resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { gzipSync } from 'node:zlib';

// The optional argument supports unpacking an npm tarball without changing the
// project's dependency files: node scripts/vendor-camera.mjs /path/to/package
const VERSION = '1.2.3';
const MODEL_URL = 'https://huggingface.co/litert-community/MediaPipe-HandLandmarker-Full/resolve/main/hand_landmarker.task';
const MODEL_SHA256 = 'fbc2a30080c3c557093b5ddfc334698132eb341044ccee322ccf8bcf3607cde1';
const root = new URL('../', import.meta.url);
const packageDir = process.argv[2]
  ? resolve(process.argv[2])
  : fileURLToPath(new URL('node_modules/@mediapipe/tasks-vision/', root));
const destination = new URL('dist/vendor/mediapipe/', root);
const packageInfo = JSON.parse(await readFile(resolve(packageDir, 'package.json'), 'utf8'));
if (packageInfo.name !== '@mediapipe/tasks-vision' || packageInfo.version !== VERSION) {
  throw new Error(`Expected @mediapipe/tasks-vision ${VERSION}; found ${packageInfo.name} ${packageInfo.version}.`);
}

await mkdir(new URL('wasm/', destination), { recursive: true });
const runtimeFiles = [
  'vision_bundle.mjs',
  'vision_bundle.mjs.map',
  'wasm/vision_wasm_internal.js',
  'wasm/vision_wasm_internal.wasm',
];
for (const path of runtimeFiles) {
  await copyFile(resolve(packageDir, path), new URL(path, destination));
}

const hash = bytes => createHash('sha256').update(bytes).digest('hex');
const modelPath = new URL('hand_landmarker.task', destination);
let model;
try { model = await readFile(modelPath); } catch { /* Fetch below when not already vendored. */ }
if (!model || hash(model) !== MODEL_SHA256) {
  const response = await fetch(MODEL_URL, { signal: AbortSignal.timeout(120_000) });
  if (!response.ok) throw new Error(`Hand model download failed: HTTP ${response.status}.`);
  const downloaded = Buffer.from(await response.arrayBuffer());
  if (hash(downloaded) !== MODEL_SHA256) {
    throw new Error('The upstream hand model changed. Review it before updating the pinned SHA-256.');
  }
  await writeFile(modelPath, downloaded);
}

const assets = {};
for (const path of [...runtimeFiles, 'hand_landmarker.task']) {
  const data = await readFile(new URL(path, destination));
  assets[path] = { bytes: data.length, sha256: hash(data) };
}
await writeFile(new URL('manifest.json', destination), `${JSON.stringify({
  package: '@mediapipe/tasks-vision',
  version: VERSION,
  modelSource: MODEL_URL,
  assets,
}, null, 2)}\n`);

// Keep the large WASM binary losslessly compressed in Git. The built runtime
// retains the original bytes and URL; deployment needs only Node's built-ins.
const cache = new URL('vendor-cache/mediapipe/', root);
await mkdir(cache, { recursive: true });
const wasm = await readFile(new URL('wasm/vision_wasm_internal.wasm', destination));
await writeFile(new URL('vision_wasm_internal.wasm.gz', cache), gzipSync(wasm, { level: 9 }));

await writeFile(new URL('NOTICE.md', destination), `# MediaPipe hand tracking assets\n\n` +
  `The Amp Playground uses @mediapipe/tasks-vision ${VERSION}, distributed under the Apache License 2.0. ` +
  `See LICENSE in this directory. Runtime files are copied without modification from the npm package.\n\n` +
  `Package: https://www.npmjs.com/package/@mediapipe/tasks-vision/v/${VERSION}\n\n` +
  `Source: https://github.com/google-ai-edge/mediapipe\n\n` +
  `Hand model: ${MODEL_URL}\n\n` +
  `Model SHA-256: ${MODEL_SHA256}\n\n` +
  `The model bundle is the HandLandmarker Full model linked from Google's MediaPipe documentation:\n` +
  `https://developers.google.com/edge/mediapipe/solutions/vision/hand_landmarker?tab=Web\n\n` +
  `All assets are served from the same origin and loaded only when the visitor enables camera gestures. ` +
  `Camera frames are processed on the visitor's device; the playground does not upload or record them.\n\n` +
  `The WASM source is stored losslessly compressed at vendor-cache/mediapipe/vision_wasm_internal.wasm.gz. ` +
  `Before deployment, node scripts/prepare-amp-runtime.mjs verifies its SHA-256 and restores the original runtime file.\n\n` +
  `Rebuild all vendor assets: npm install, then node scripts/vendor-camera.mjs. The script verifies the package version and model digest.\n`);

console.log(`Vendored MediaPipe ${VERSION} and the verified hand model (${Object.values(assets).reduce((sum, asset) => sum + asset.bytes, 0)} bytes).`);
