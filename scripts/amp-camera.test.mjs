import test from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';

const productionSource = await readFile(new URL('../dist/amps/playground/camera.js', import.meta.url), 'utf8');
let harnessId = 0;

// Execute the actual production classifier/controller in Node. Only the SDK
// import and import.meta URL base are replaced. This keeps browser hardware and
// network access impossible, without adding test-only production API exports.
async function loadController() {
  let source = productionSource;
  for (const [original, replacement] of [
    ["new URL('../../vendor/mediapipe/', import.meta.url)", "new URL('https://amp-test.invalid/mediapipe/')"],
    ["await import(new URL('vision_bundle.mjs', VENDOR).href)", 'await globalThis.__ampCameraTestImport()'],
  ]) {
    assert.equal(source.split(original).length - 1, 1, `Update the test harness for the changed source anchor: ${original}`);
    source = source.replace(original, replacement);
  }
  source += `\nexport { classifyGesture };\n//# sourceURL=amp-camera-test-${++harnessId}.mjs\n`;
  return import(`data:text/javascript;base64,${Buffer.from(source).toString('base64')}`);
}

function hand(count, { thumb = count === 5, fingers } = {}) {
  const points = Array.from({ length: 21 }, () => ({ x: 0.5, y: 0.6, z: 0 }));
  points[0] = { x: 0.5, y: 0.85, z: 0 };
  const thumbPoints = thumb
    ? [[0.41, 0.79], [0.34, 0.73], [0.26, 0.69], [0.18, 0.65]]
    : [[0.39, 0.78], [0.37, 0.70], [0.40, 0.66], [0.48, 0.66]];
  thumbPoints.forEach(([x, y], index) => { points[index + 1] = { x, y, z: 0 }; });
  const extended = fingers ?? Array.from({ length: Math.min(count - (thumb ? 1 : 0), 4) }, (_, index) => index);
  const bases = [[5, 0.4, 0.62], [9, 0.5, 0.6], [13, 0.6, 0.62], [17, 0.7, 0.68]];
  for (let finger = 0; finger < 4; finger++) {
    const [start, x, y] = bases[finger];
    const offsets = extended.includes(finger) ? [0, -0.13, -0.23, -0.34] : [0, -0.10, -0.04, 0.06];
    for (let joint = 0; joint < 4; joint++) points[start + joint] = { x, y: y + offsets[joint], z: 0 };
  }
  return points;
}

// Articulated 3-D bones model a naturally raised finger and a loose curl, not
// the perfectly straight / tightly doubled-back 2-D extremes above. The thumb
// rests beside the index base instead of being squeezed across the palm.
function relaxedHand(count, { thumb = count === 5, fingers, curl = [50, 60], raised = [12, 8], thumbAtSide = false } = {}) {
  const points = hand(count, { thumb, fingers });
  const extended = fingers ?? Array.from({ length: count - Number(thumb) }, (_, index) => index);
  for (let finger = 0; finger < 4; finger++) {
    const start = 5 + finger * 4, base = points[start];
    const bends = extended.includes(finger) ? raised : curl;
    const scale = [0.92, 1, 0.92, 0.76][finger], splay = [-0.17, 0, 0.08, 0.2][finger];
    const lengths = [0.12, 0.085, 0.065].map(length => length * scale);
    const angles = [0, bends[0], bends[0] + bends[1]].map(degrees => degrees * Math.PI / 180);
    let previous = base;
    for (let bone = 0; bone < 3; bone++) {
      const forward = lengths[bone] * Math.cos(angles[bone]);
      previous = {
        x: previous.x + forward * Math.sin(splay),
        y: previous.y - forward * Math.cos(splay),
        z: previous.z - lengths[bone] * Math.sin(angles[bone]),
      };
      points[start + bone + 1] = previous;
    }
  }
  if (!thumb) {
    [[0.39, 0.78, 0], [0.33, 0.76, -0.02], [0.32, 0.73, -0.07], thumbAtSide ? [0.31, 0.75, -0.06] : [0.35, 0.72, -0.10]]
      .forEach(([x, y, z], index) => { points[index + 1] = { x, y, z }; });
  }
  return points;
}

function rotatedPose(points, { yaw = 0, pitch = 0, roll = 0, mirror = false } = {}) {
  const world = points.map(point => {
    let x = point.x - 0.5, y = point.y - 0.68, z = point.z;
    [x, z] = [x * Math.cos(yaw) + z * Math.sin(yaw), -x * Math.sin(yaw) + z * Math.cos(yaw)];
    [y, z] = [y * Math.cos(pitch) - z * Math.sin(pitch), y * Math.sin(pitch) + z * Math.cos(pitch)];
    [x, y] = [x * Math.cos(roll) - y * Math.sin(roll), x * Math.sin(roll) + y * Math.cos(roll)];
    return { x: mirror ? -x : x, y, z };
  });
  return {
    world,
    image: world.map(point => ({ x: 0.5 + point.x / (4 / 3), y: 0.6 + point.y, z: point.z / (4 / 3) })),
  };
}

function deferred() {
  let resolve;
  const promise = new Promise(done => { resolve = done; });
  return { promise, resolve };
}

function fakeStream() {
  const track = Object.assign(new EventTarget(), {
    stopped: 0,
    stop() { this.stopped++; },
  });
  return { track, stream: { getTracks: () => [track], getVideoTracks: () => [track] } };
}

function fakeOverlay() {
  let clearCount = 0;
  const point = (x, y) => assert.ok(Number.isFinite(x) && Number.isFinite(y), 'overlay must only draw finite coordinates');
  const context = {
    setTransform() {}, clearRect() { clearCount++; }, beginPath() {}, stroke() {}, fill() {},
    moveTo: point, lineTo: point, arc: point,
  };
  return { style: {}, width: 320, height: 240, clientWidth: 320, clientHeight: 240, getContext: () => context, get clearCount() { return clearCount; } };
}

async function flushUntil(predicate) {
  for (let iteration = 0; iteration < 50 && !predicate(); iteration++) await Promise.resolve();
  assert.ok(predicate(), 'Expected asynchronous setup step did not finish.');
}

async function withEnvironment(callback) {
  const keys = ['window', 'document', 'isSecureContext', 'navigator', 'requestAnimationFrame', 'cancelAnimationFrame', '__ampCameraTestImport'];
  const original = new Map(keys.map(key => [key, Object.getOwnPropertyDescriptor(globalThis, key)]));
  const environment = {
    webgl: true,
    imports: 0,
    captures: 0,
    captureOptions: [],
    frames: new Map(),
    nextFrame: 0,
    currentHand: null,
    currentWorld: null,
    detectors: [],
    controllers: [],
    defaultStream: fakeStream(),
  };
  const sdk = {
    FilesetResolver: { async forVisionTasks() { return {}; } },
    HandLandmarker: {
      async createFromOptions() {
        const detector = {
          closed: 0,
          close() { this.closed++; },
          detectForVideo() {
            return {
              landmarks: environment.currentHand ? [environment.currentHand] : [],
              worldLandmarks: environment.currentWorld ? [environment.currentWorld] : [],
            };
          },
        };
        environment.detectors.push(detector);
        return detector;
      },
    },
  };
  environment.sdk = sdk;
  environment.importFactory = async () => sdk;
  environment.captureFactory = async () => environment.defaultStream.stream;
  const fakeDocument = Object.assign(new EventTarget(), {
    hidden: false,
    createElement: () => ({
      getContext: () => environment.webgl ? { getExtension: () => ({ loseContext() {} }) } : null,
    }),
  });
  const globals = {
    window: new EventTarget(),
    document: fakeDocument,
    isSecureContext: true,
    navigator: {
      mediaDevices: {
        getUserMedia(options) {
          environment.captures++;
          environment.captureOptions.push(options);
          return environment.captureFactory();
        },
      },
    },
    requestAnimationFrame: callback => {
      const id = ++environment.nextFrame;
      environment.frames.set(id, callback);
      return id;
    },
    cancelAnimationFrame: id => environment.frames.delete(id),
    __ampCameraTestImport: () => {
      environment.imports++;
      return environment.importFactory();
    },
  };
  for (const [key, value] of Object.entries(globals)) {
    Object.defineProperty(globalThis, key, { value, configurable: true, writable: true });
  }
  try {
    const { createGestureCamera } = await loadController();
    environment.create = (callbacks = {}) => {
      const video = {
        style: { transform: 'rotate(0deg)' },
        pause() {},
        async play() {},
        readyState: 2,
        currentTime: 0,
        videoWidth: 640,
        videoHeight: 480,
      };
      const camera = createGestureCamera({ video, ...callbacks });
      environment.controllers.push(camera);
      return { camera, video };
    };
    environment.tick = (video, timestamp, points, world = points) => {
      environment.currentHand = points;
      environment.currentWorld = world;
      video.currentTime += 0.08;
      const next = environment.frames.entries().next().value;
      assert.ok(next, 'An inference frame should be scheduled.');
      environment.frames.delete(next[0]);
      next[1](timestamp);
    };
    await callback(environment);
  } finally {
    for (const controller of environment.controllers) controller.dispose();
    for (const key of keys) {
      const descriptor = original.get(key);
      if (descriptor) Object.defineProperty(globalThis, key, descriptor);
      else delete globalThis[key];
    }
  }
}

test('recognizes fist and slots 1–5, counting the thumb and alternative finger combinations', async () => {
  const { classifyGesture } = await loadController();
  for (const count of [0, 1, 2, 3, 4, 5]) {
    const points = hand(count);
    assert.equal(classifyGesture(points, points, 4 / 3), count, `Expected ${count} fingers.`);
  }
  for (const [count, options] of [
    [1, { thumb: true, fingers: [] }],
    [2, { thumb: true, fingers: [0] }],
    [3, { thumb: true, fingers: [0, 1] }],
    [2, { thumb: false, fingers: [0, 3] }],
  ]) {
    const points = hand(count, options);
    assert.equal(classifyGesture(points, points, 4 / 3), count);
  }
});

test('finger count survives rotated and mirrored hand poses', async () => {
  const { classifyGesture } = await loadController();
  for (const count of [0, 1, 2, 3, 4, 5]) {
    for (const angle of [Math.PI / 2, -Math.PI / 2, Math.PI]) {
      const points = hand(count).map(point => ({
        x: 0.5 + (point.x - 0.5) * Math.cos(angle) - (point.y - 0.6) * Math.sin(angle),
        y: 0.6 + (point.x - 0.5) * Math.sin(angle) + (point.y - 0.6) * Math.cos(angle),
        z: 0,
      }));
      assert.equal(classifyGesture(points, points, 4 / 3), count);
      const mirrored = points.map(point => ({ ...point, x: 1 - point.x }));
      assert.equal(classifyGesture(mirrored, mirrored, 4 / 3), count);
    }
  }
});

test('numbered poses accept loosely curled fingers and a relaxed thumb without requiring a fist', async () => {
  const { classifyGesture } = await loadController();
  for (const count of [1, 2, 3, 4, 5]) for (const curl of [[45, 65], [50, 60], [65, 50]]) {
    for (const thumbAtSide of [false, true]) {
      const points = relaxedHand(count, { curl, thumbAtSide });
      assert.equal(classifyGesture(points, points, 4 / 3), count, `${count} fingers, curl ${curl}, side thumb ${thumbAtSide}`);
    }
  }
  assert.equal(classifyGesture(relaxedHand(0), relaxedHand(0), 4 / 3), null,
    'a loosely cupped hand must not be mistaken for the deliberate Clean fist');
});

test('all ten ways of raising three fingers work with the remaining fingers relaxed', async () => {
  const { classifyGesture } = await loadController();
  let combinations = 0;
  for (let mask = 1; mask < 32; mask++) {
    if (mask.toString(2).replaceAll('0', '').length !== 3) continue;
    const fingers = [0, 1, 2, 3].filter(finger => mask & (1 << (finger + 1)));
    const points = relaxedHand(3, { thumb: Boolean(mask & 1), fingers });
    assert.equal(classifyGesture(points, points, 4 / 3), 3, `Three-finger mask ${mask.toString(2)}`);
    combinations++;
  }
  assert.equal(combinations, 10);
});

test('relaxed geometry survives 3-D palm tilt, screen rotation, mirror, and normalized-landmark fallback', async () => {
  const { classifyGesture } = await loadController();
  for (const count of [1, 2, 3, 4, 5]) {
    for (const options of [
      { yaw: 0.5, pitch: -0.3, roll: 0.4 }, { yaw: -0.5, pitch: 0.3, roll: -0.7 },
      { roll: Math.PI / 2 }, { roll: -Math.PI / 2 }, { roll: Math.PI },
    ]) for (const mirror of [false, true]) {
      const { image, world } = rotatedPose(relaxedHand(count), { ...options, mirror });
      assert.equal(classifyGesture(image, world, 4 / 3), count, `world: ${count} / ${JSON.stringify({ ...options, mirror })}`);
      assert.equal(classifyGesture(image, undefined, 4 / 3), count, `normalized: ${count} / ${JSON.stringify({ ...options, mirror })}`);
    }
  }
});

test('projection can resolve modest depth uncertainty while foreshortening never becomes a fist', async () => {
  const { classifyGesture } = await loadController();
  const { image, world } = rotatedPose(relaxedHand(1, { raised: [55, 15] }));
  assert.equal(classifyGesture(image, world, 4 / 3), 1, 'visible raised finger remains raised with modest depth-estimate bend');
  const pointing = hand(0);
  for (let joint = 1; joint <= 3; joint++) pointing[5 + joint] = { ...pointing[5], z: -joint * 0.1 };
  const pose = rotatedPose(pointing);
  assert.notEqual(classifyGesture(pose.image, pose.world, 4 / 3), 0, 'a straight finger facing the lens cannot trigger Clean');
  const collapsedProjection = pose.image.map(point => ({ ...point, z: 0 }));
  assert.equal(classifyGesture(collapsedProjection, undefined, 4 / 3), null,
    'missing depth with a collapsed finger must remain uncertain');
});

test('a half-spread thumb, dangling points, invalid depth, and edge-on palms stay uncertain', async () => {
  const { classifyGesture } = await loadController();
  const thumbBetween = hand(4);
  [[0.39, 0.78], [0.34, 0.73], [0.30, 0.70], [0.29, 0.68]]
    .forEach(([x, y], index) => { thumbBetween[index + 1] = { x, y, z: 0 }; });
  const missingPoint = hand(0); missingPoint[11] = null;
  const sparse = hand(0); delete sparse[11];
  const missingBone = hand(0); missingBone[8] = { ...missingBone[7] };
  const badDepth = hand(0); badDepth[7].z = NaN;
  const infiniteDepth = hand(2); infiniteDepth[4].z = Infinity;
  const tiny = hand(0).map(point => ({ x: 0.5 + (point.x - 0.5) * 0.08, y: 0.5 + (point.y - 0.5) * 0.08, z: 0 }));
  const edgeOn = hand(0).map(point => ({ ...point, x: 0.5 + (point.x - 0.5) * 0.1 }));
  for (const points of [thumbBetween, missingPoint, sparse, missingBone, badDepth, infiniteDepth, tiny, edgeOn])
    assert.equal(classifyGesture(points, points, 4 / 3), null);
  assert.equal(classifyGesture(hand(0), badDepth, 4 / 3), null, 'invalid world depth cannot be interpreted as a valid fist');
  for (const world of [sparse, missingPoint, hand(0).slice(0, 20)])
    assert.equal(classifyGesture(hand(0), world, 4 / 3), null, 'incomplete world coordinates cannot trigger a normalized-landmark fallback');
});

test('missing, clipped, partial, uncertain or invalid hands return null and never bypass effects', async () => {
  const { classifyGesture } = await loadController();
  const clipped = hand(0);
  clipped[8].x = -0.01;
  const malformed = hand(0);
  malformed[5].x = NaN;
  const uncertain = hand(0);
  uncertain[6] = { x: 0.4, y: 0.52, z: 0 };
  uncertain[7] = { x: 0.48, y: 0.46, z: 0 };
  uncertain[8] = { x: 0.5, y: 0.42, z: 0 };
  const collapsed = Array.from({ length: 21 }, () => ({ x: 0.5, y: 0.5, z: 0 }));
  for (const points of [null, [], hand(0).slice(0, 20), clipped, malformed, uncertain, collapsed]) {
    assert.equal(classifyGesture(points, points, 4 / 3), null);
  }
});

test('WebGL preflight stops before SDK download or camera permission when unsupported', async () => {
  await withEnvironment(async environment => {
    environment.webgl = false;
    const statuses = [];
    const { camera } = environment.create({ onStatus: status => statuses.push(status) });
    assert.equal(await camera.start(), false);
    assert.equal(environment.imports, 0);
    assert.equal(environment.captures, 0);
    assert.equal(camera.active, false);
    assert.equal(statuses.at(-1).state, 'error');
    assert.match(statuses.at(-1).message, /WebGL/);
  });
});

test('cancelling SDK initialization never requests a camera', async () => {
  await withEnvironment(async environment => {
    const moduleReady = deferred();
    environment.importFactory = () => moduleReady.promise;
    const { camera } = environment.create();
    const starting = camera.start();
    camera.stop();
    moduleReady.resolve(environment.sdk);
    assert.equal(await starting, false);
    assert.equal(environment.captures, 0);
    assert.equal(environment.detectors.length, 0);
    assert.equal(camera.active, false);
  });
});

test('camera permission resolving after disable immediately stops the late stream and model', async () => {
  await withEnvironment(async environment => {
    const permission = deferred();
    environment.captureFactory = () => permission.promise;
    const { camera } = environment.create();
    const starting = camera.start();
    await flushUntil(() => environment.captures === 1);
    camera.stop();
    const late = fakeStream();
    permission.resolve(late.stream);
    assert.equal(await starting, false);
    assert.equal(late.track.stopped, 1);
    assert.equal(camera.active, false);
    assert.equal(environment.frames.size, 0);
    assert.ok(environment.detectors.every(detector => detector.closed === 1));
  });
});

test('slots require 520 ms of stable frames and fist requires the longer 650 ms hold', async () => {
  await withEnvironment(async environment => {
    const cues = [];
    const { camera, video } = environment.create({ onGesture: gesture => cues.push(gesture) });
    assert.equal(await camera.start(), true);
    assert.equal(environment.captureOptions[0].audio, false);
    for (let time = 0; time <= 480; time += 80) environment.tick(video, time, hand(5));
    assert.deepEqual(cues, []);
    environment.tick(video, 560, hand(5));
    assert.deepEqual(cues, [5]);
    for (let time = 640; time <= 1280; time += 80) environment.tick(video, time, hand(0));
    assert.deepEqual(cues, [5], 'A 640 ms fist hold must not bypass effects.');
    environment.tick(video, 1360, hand(0));
    assert.deepEqual(cues, [5, 0]);
  });
});

test('a relaxed three-finger pose with small landmark jitter completes the ordinary stable hold', async () => {
  await withEnvironment(async environment => {
    const cues = [];
    const { camera, video } = environment.create({ onGesture: gesture => cues.push(gesture) });
    assert.equal(await camera.start(), true);
    for (let frame = 0; frame <= 12; frame++) {
      const points = relaxedHand(3).map((point, index) => ({
        x: point.x + 0.0015 * Math.sin(frame * 1.7 + index),
        y: point.y + 0.0015 * Math.cos(frame * 1.3 + index * 0.7),
        z: point.z + 0.0015 * Math.sin(frame * 1.1 + index * 0.3),
      }));
      environment.tick(video, frame * 80, points);
      assert.deepEqual(cues, frame < 7 ? [] : [3]);
    }
  });
});

test('uncertain or clipped frames break holds and a loose hand never fires Clean', async () => {
  await withEnvironment(async environment => {
    const cues = [];
    const { camera, video } = environment.create({ onGesture: gesture => cues.push(gesture) });
    assert.equal(await camera.start(), true);
    const clipped = hand(0); clipped[20].x = 1.01;
    for (let frame = 0; frame < 20; frame++) environment.tick(video, frame * 80, relaxedHand(0));
    assert.deepEqual(cues, [], 'a long relaxed closed-looking hand is not an intentional fist');
    for (let frame = 20; frame < 26; frame++) environment.tick(video, frame * 80, hand(0));
    environment.tick(video, 26 * 80, clipped);
    for (let frame = 27; frame < 35; frame++) environment.tick(video, frame * 80, hand(0));
    assert.deepEqual(cues, [], 'a clipped frame cannot count toward the longer fist hold');
    environment.tick(video, 35 * 80, null);
    for (let frame = 36; frame < 43; frame++) environment.tick(video, frame * 80, relaxedHand(2));
    assert.deepEqual(cues, [], 'missing-hand time cannot complete a numbered hold');
    environment.tick(video, 43 * 80, relaxedHand(2));
    assert.deepEqual(cues, [2]);
  });
});

test('malformed frames clear the overlay and hold without terminating the camera', async () => {
  await withEnvironment(async environment => {
    const cues = [], statuses = [];
    const overlay = fakeOverlay();
    const { camera, video } = environment.create({ canvas: overlay, onGesture: gesture => cues.push(gesture), onStatus: status => statuses.push(status) });
    assert.equal(await camera.start(), true);
    const missing = hand(0); missing[11] = null;
    const sparse = hand(0); delete sparse[11];
    const badXY = hand(0); badXY[8].x = NaN;
    const badZ = hand(0); badZ[4].z = Infinity;
    let timestamp = 0;
    const partialHold = () => {
      for (let frame = 0; frame < 6; frame++) environment.tick(video, timestamp += 80, relaxedHand(3));
    };
    for (const points of [null, [], hand(0).slice(0, 20), missing, sparse, badXY, badZ]) {
      partialHold();
      const beforeClear = overlay.clearCount;
      environment.tick(video, timestamp += 80, points);
      assert.equal(overlay.clearCount, beforeClear + 1, 'an invalid frame must clear the previous hand overlay');
      assert.equal(camera.active, true, 'an invalid observation is not a capture failure');
      assert.deepEqual(cues, [], 'malformed observations must break a numbered hold');
    }
    for (const world of [hand(0).slice(0, 20), missing, sparse, badZ]) {
      partialHold();
      environment.tick(video, timestamp += 80, hand(0), world);
      assert.equal(camera.active, true);
      assert.deepEqual(cues, [], 'invalid world observations cannot cue a number or Clean');
    }
    assert.equal(environment.defaultStream.track.stopped, 0);
    assert.equal(environment.detectors[0].closed, 0);
    assert.equal(statuses.some(status => status.state === 'error'), false);
    for (let frame = 0; frame < 8; frame++) {
      environment.tick(video, timestamp += 80, relaxedHand(3));
      assert.deepEqual(cues, frame < 7 ? [] : [3], 'recovery needs a new complete stable hold');
    }
  });
});

test('a genuine detector exception still stops capture and reports an error', async () => {
  await withEnvironment(async environment => {
    const statuses = [], cues = [];
    const { camera, video } = environment.create({ canvas: fakeOverlay(), onStatus: status => statuses.push(status), onGesture: gesture => cues.push(gesture) });
    assert.equal(await camera.start(), true);
    environment.detectors[0].detectForVideo = () => { throw new Error('GPU device lost'); };
    environment.tick(video, 0, hand(3));
    assert.equal(camera.active, false);
    assert.equal(statuses.at(-1).state, 'error');
    assert.equal(environment.defaultStream.track.stopped, 1);
    assert.equal(environment.detectors[0].closed, 1);
    assert.deepEqual(cues, []);
  });
});

test('direct 5 → fist → 1 changes work, unchanged poses latch, and absent hands only rearm', async () => {
  await withEnvironment(async environment => {
    const cues = [];
    const progress = [];
    const { camera, video } = environment.create({
      onGesture: gesture => cues.push(gesture),
      onProgress: value => progress.push(value),
    });
    assert.equal(await camera.start(), true);
    for (let frame = 0; frame < 15; frame++) environment.tick(video, frame * 80, hand(5));
    assert.deepEqual(cues, [5]);
    for (let frame = 15; frame < 27; frame++) environment.tick(video, frame * 80, hand(0));
    assert.deepEqual(cues, [5, 0]);
    const thumbOnly = hand(1, { thumb: true, fingers: [] });
    for (let frame = 27; frame < 40; frame++) environment.tick(video, frame * 80, thumbOnly);
    assert.deepEqual(cues, [5, 0, 1]);
    for (let frame = 40; frame < 50; frame++) environment.tick(video, frame * 80, null);
    assert.deepEqual(cues, [5, 0, 1], 'Losing the hand must never bypass effects.');
    assert.deepEqual(progress.at(-1), { gesture: null, progress: 0 });
    for (let frame = 50; frame < 60; frame++) environment.tick(video, frame * 80, hand(1));
    assert.deepEqual(cues, [5, 0, 1, 1]);
  });
});

test('stalled frames do not count toward a stable hold', async () => {
  await withEnvironment(async environment => {
    const cues = [];
    const { camera, video } = environment.create({ onGesture: gesture => cues.push(gesture) });
    assert.equal(await camera.start(), true);
    environment.tick(video, 0, hand(2));
    environment.tick(video, 80, hand(2));
    environment.tick(video, 2000, hand(2));
    assert.deepEqual(cues, []);
    for (let time = 2080; time <= 2480; time += 80) environment.tick(video, time, hand(2));
    assert.deepEqual(cues, []);
    environment.tick(video, 2560, hand(2));
    assert.deepEqual(cues, [2]);
  });
});

test('backgrounding stops tracks and model once; dispose clears progress and restores the video', async () => {
  await withEnvironment(async environment => {
    const progress = [];
    const { camera, video } = environment.create({ onProgress: value => progress.push(value) });
    assert.equal(await camera.start(), true);
    assert.equal(video.style.transform, 'scaleX(-1)');
    document.hidden = true;
    document.dispatchEvent(new Event('visibilitychange'));
    assert.equal(camera.active, false);
    assert.equal(environment.defaultStream.track.stopped, 1);
    assert.equal(environment.frames.size, 0);
    assert.equal(video.srcObject, null);
    camera.stop();
    camera.dispose();
    camera.dispose();
    assert.equal(environment.defaultStream.track.stopped, 1);
    assert.ok(environment.detectors.every(detector => detector.closed === 1));
    assert.equal(video.style.transform, 'rotate(0deg)');
    assert.deepEqual(progress.at(-1), { gesture: null, progress: 0 });
    assert.equal(await camera.start(), false);
  });
});

test('browser camera termination ends tracking and reports a recoverable error', async () => {
  await withEnvironment(async environment => {
    const statuses = [];
    const { camera } = environment.create({ onStatus: status => statuses.push(status) });
    assert.equal(await camera.start(), true);
    environment.defaultStream.track.dispatchEvent(new Event('ended'));
    assert.equal(camera.active, false);
    assert.equal(environment.frames.size, 0);
    assert.equal(environment.defaultStream.track.stopped, 1);
    assert.ok(environment.detectors.every(detector => detector.closed === 1));
    assert.equal(statuses.at(-1).state, 'error');
    assert.match(statuses.at(-1).message, /camera stopped/i);
  });
});
