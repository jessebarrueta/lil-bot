// Optional, on-device gesture control. All runtime/model assets are same-origin.
// Vendored with scripts/vendor-camera.mjs from @mediapipe/tasks-vision 1.2.3.
const VENDOR = new URL('../../vendor/mediapipe/', import.meta.url);
const HOLD_MS = 520;
const FIST_HOLD_MS = 650;
const RELEASE_MS = 240;
const FRAME_MS = 80;
const FINGERS = [[5, 6, 7, 8], [9, 10, 11, 12], [13, 14, 15, 16], [17, 18, 19, 20]];
const CONNECTIONS = [
  [0, 1], [1, 2], [2, 3], [3, 4], [0, 5], [5, 6], [6, 7], [7, 8],
  [5, 9], [9, 10], [10, 11], [11, 12], [9, 13], [13, 14], [14, 15],
  [15, 16], [13, 17], [0, 17], [17, 18], [18, 19], [19, 20],
];
// The classic WASM loader uses shared initialization hooks. Serialize creation
// when a visitor quickly turns tracking off and on while assets are loading.
let detectorInitialization = Promise.resolve();

function distance(a, b) {
  return Math.hypot(a.x - b.x, a.y - b.y, (a.z || 0) - (b.z || 0));
}

function jointCosine(a, b, c) {
  const ab = [a.x - b.x, a.y - b.y, (a.z || 0) - (b.z || 0)];
  const cb = [c.x - b.x, c.y - b.y, (c.z || 0) - (b.z || 0)];
  const denominator = Math.hypot(...ab) * Math.hypot(...cb);
  return denominator > 0.000001
    ? (ab[0] * cb[0] + ab[1] * cb[1] + ab[2] * cb[2]) / denominator
    : 1;
}

// Count all five fingers, including the thumb. Every finger must be explicitly
// extended or folded: missing/uncertain landmarks are null, NEVER a closed fist.
// Distances, joint angles and palm-relative positions tolerate hand rotation.
function classifyGesture(landmarks, worldLandmarks, aspect) {
  if (!landmarks || landmarks.length !== 21) return null;
  if (landmarks.some(point => !Number.isFinite(point.x) || !Number.isFinite(point.y)
    || point.x < 0.01 || point.x > 0.99 || point.y < 0.01 || point.y > 0.99)) return null;
  // Tiny, edge-on or clipped hands cannot safely trigger effects bypass.
  if (Math.hypot(landmarks[0].x - landmarks[9].x, landmarks[0].y - landmarks[9].y) < 0.055
    || Math.hypot(landmarks[5].x - landmarks[17].x, landmarks[5].y - landmarks[17].y) < 0.045) return null;
  const points = worldLandmarks?.length === 21
    ? worldLandmarks
    : landmarks.map(point => ({ x: point.x * aspect, y: point.y, z: (point.z || 0) * aspect }));
  if (points.some(point => !Number.isFinite(point.x) || !Number.isFinite(point.y))) return null;
  const palmWidth = distance(points[5], points[17]);
  const palmLength = distance(points[0], points[9]);
  if (palmWidth < 0.00001 || palmLength < 0.00001
    || palmWidth / palmLength < 0.45 || palmWidth / palmLength > 2.2) return null;
  const fingers = FINGERS.map(([mcp, pip, dip, tip]) => {
    const bend = jointCosine(points[mcp], points[pip], points[dip]);
    const straight = bend < -0.72
      && jointCosine(points[pip], points[dip], points[tip]) < -0.64;
    const reachesOut = distance(points[0], points[tip]) > distance(points[0], points[pip]) * 1.1;
    if (straight && reachesOut) return 1;
    const explicitlyFolded = bend > -0.35
      && distance(points[0], points[tip]) < distance(points[0], points[pip]) * 1.08
      && distance(points[tip], points[mcp]) < distance(points[mcp], points[pip]) * 1.8;
    return explicitlyFolded ? 0 : null;
  });
  if (fingers.includes(null)) return null;

  // A thumb extends sideways relative to the palm, not always upward on screen.
  // This works for either hand without depending on mirrored handedness labels.
  const radial = {
    x: (points[5].x - points[17].x) / palmWidth,
    y: (points[5].y - points[17].y) / palmWidth,
    z: ((points[5].z || 0) - (points[17].z || 0)) / palmWidth,
  };
  const thumbSide = (points[4].x - points[5].x) * radial.x
    + (points[4].y - points[5].y) * radial.y
    + ((points[4].z || 0) - (points[5].z || 0)) * radial.z;
  const thumbStraight = jointCosine(points[2], points[3], points[4]) < -0.64
    && jointCosine(points[1], points[2], points[3]) < -0.2;
  const thumbExtended = thumbStraight && thumbSide > palmWidth * 0.25
    && distance(points[4], points[9]) > palmWidth * 0.75;
  const thumbFolded = distance(points[4], points[9]) < palmWidth * 0.7
    && (jointCosine(points[2], points[3], points[4]) > -0.55 || thumbSide < palmWidth * 0.1);
  if (!thumbExtended && !thumbFolded) return null;
  return fingers.reduce((count, finger) => count + finger, thumbExtended ? 1 : 0);
}

function hasWebGL() {
  // MediaPipe needs a GL context for image input even with the CPU delegate.
  // Check before importing/fetching the large runtime or requesting a camera.
  try {
    const probe = document.createElement('canvas');
    const gl = probe.getContext('webgl2') || probe.getContext('webgl');
    if (!gl) return false;
    gl.getExtension('WEBGL_lose_context')?.loseContext();
    return true;
  } catch {
    return false;
  }
}

function failureMessage(error) {
  if (error?.name === 'NotAllowedError' || error?.name === 'SecurityError') {
    return 'Camera access was not allowed. Enable it in your browser or use the preset buttons.';
  }
  if (error?.name === 'NotFoundError' || error?.name === 'OverconstrainedError') {
    return 'No usable camera was found. The preset buttons still work.';
  }
  if (error?.name === 'NotReadableError' || error?.name === 'AbortError') {
    return 'The camera could not start. Close other camera apps, then try again.';
  }
  return 'Hand tracking could not load. Try again, or use the preset buttons.';
}

/**
 * Optional camera controller. start() returns true once tracking is running,
 * false after cancellation/failure. No camera or model work occurs on creation.
 * onGesture receives 1..5 for performance slots and 0 only for a closed fist.
 * onProgress receives {gesture: null|0|1|2|3|4|5, progress: 0..1}; null clears.
 * A new stable pose can follow another without lowering the hand. An unchanged
 * pose triggers once; lowering the hand rearms that same pose.
 * The video is mirrored here. The overlay already mirrors its coordinates, so
 * the canvas must not receive a second CSS scaleX(-1).
 */
export function createGestureCamera({ video, canvas, onGesture, onStatus, onProgress } = {}) {
  if (!video) throw new TypeError('A video element is required for camera gestures.');
  let generation = 0;
  let active = false;
  let disposed = false;
  let pending = null;
  let detector = null;
  let stream = null;
  let animation = 0;
  let lastFrameAt = -Infinity;
  let lastVideoTime = -1;
  let candidate = null;
  let candidateSince = 0;
  let latched = null;
  let releaseSince = null;
  let lastStatus = '';
  const closedDetectors = new WeakSet();
  const originalTransform = video.style.transform;
  const originalCanvasTransform = canvas?.style.transform;
  const context = canvas?.getContext('2d') || null;

  function status(state, message) {
    const key = `${state}:${message}`;
    if (key === lastStatus) return;
    lastStatus = key;
    onStatus?.({ state, message });
  }

  function clearOverlay() {
    if (context) context.clearRect(0, 0, canvas.width, canvas.height);
  }

  function resetPose() {
    candidate = null;
    candidateSince = 0;
    latched = null;
    releaseSince = null;
    onProgress?.({ gesture: null, progress: 0 });
    clearOverlay();
  }

  function closeDetector(instance) {
    if (instance && !closedDetectors.has(instance)) {
      closedDetectors.add(instance);
      try { instance.close(); } catch { /* Already released by a failed initialization. */ }
    }
  }

  function stopStream(value) {
    value?.getTracks().forEach(track => track.stop());
  }

  function release() {
    cancelAnimationFrame(animation);
    animation = 0;
    active = false;
    stopStream(stream);
    stream = null;
    closeDetector(detector);
    detector = null;
    video.pause();
    video.srcObject = null;
    lastFrameAt = -Infinity;
    lastVideoTime = -1;
    resetPose();
  }

  function stop() {
    generation += 1;
    pending = null;
    release();
    status('off', 'Camera off.');
  }

  function drawHand(landmarks, progress) {
    if (!context) return;
    const width = canvas.clientWidth || video.videoWidth || 320;
    const height = canvas.clientHeight || video.videoHeight || 240;
    const dpr = Math.min(globalThis.devicePixelRatio || 1, 2);
    const pixelWidth = Math.round(width * dpr);
    const pixelHeight = Math.round(height * dpr);
    if (canvas.width !== pixelWidth || canvas.height !== pixelHeight) {
      canvas.width = pixelWidth;
      canvas.height = pixelHeight;
    }
    context.setTransform(dpr, 0, 0, dpr, 0, 0);
    context.clearRect(0, 0, width, height);
    if (!landmarks) return;
    // Match object-fit: cover on the preview, including its mirrored image.
    const sourceWidth = video.videoWidth || 640;
    const sourceHeight = video.videoHeight || 480;
    const scale = Math.max(width / sourceWidth, height / sourceHeight);
    const offsetX = (width - sourceWidth * scale) / 2;
    const offsetY = (height - sourceHeight * scale) / 2;
    const points = landmarks.map(point => ({
      x: offsetX + (1 - point.x) * sourceWidth * scale,
      y: offsetY + point.y * sourceHeight * scale,
    }));
    context.strokeStyle = latched !== null && candidate === latched ? '#bcf4a2' : '#ff9a51';
    context.fillStyle = latched !== null && candidate === latched ? '#bcf4a2' : '#fff3df';
    context.lineWidth = 1.7;
    context.globalAlpha = 0.85;
    context.beginPath();
    for (const [a, b] of CONNECTIONS) {
      context.moveTo(points[a].x, points[a].y);
      context.lineTo(points[b].x, points[b].y);
    }
    context.stroke();
    for (const point of points) {
      context.beginPath();
      context.arc(point.x, point.y, 2.3, 0, Math.PI * 2);
      context.fill();
    }
    if (progress > 0 && candidate !== null) {
      context.lineWidth = 3;
      context.beginPath();
      context.arc(points[0].x, points[0].y, 13, -Math.PI / 2, -Math.PI / 2 + progress * Math.PI * 2);
      context.stroke();
    }
    context.globalAlpha = 1;
  }

  function trackGesture(gesture, hasHand, timestamp) {
    if (gesture === null) {
      candidate = null;
      candidateSince = 0;
      releaseSince ??= timestamp;
      if (timestamp - releaseSince >= RELEASE_MS) latched = null;
      onProgress?.({ gesture: null, progress: 0 });
      status(hasHand ? 'tracking' : 'ready', hasHand
        ? 'Keep your whole hand visible. Hold 1–5 fingers or a closed fist.'
        : 'Camera ready. Hold 1–5 fingers for a slot; close your fist for effects off.');
      return 0;
    }
    releaseSince = null;
    if (gesture === latched) {
      candidate = gesture;
      status('tracking', gesture === 0 ? 'Effects off. Show a new pose to select a slot.' : `Slot ${gesture} cued. Show a new pose to change slots.`);
      onProgress?.({ gesture, progress: 1 });
      return 1;
    }
    if (gesture !== candidate) {
      candidate = gesture;
      candidateSince = timestamp;
    }
    const progress = Math.min(1, (timestamp - candidateSince) / (gesture === 0 ? FIST_HOLD_MS : HOLD_MS));
    onProgress?.({ gesture, progress });
    if (progress >= 1) {
      latched = gesture;
      status('tracking', gesture === 0 ? 'Effects off. Show a new pose to select a slot.' : `Slot ${gesture} cued. Show a new pose to change slots.`);
      onGesture?.(gesture);
    } else {
      status('tracking', gesture === 0 ? 'Hold your closed fist steady…' : `Hold ${gesture} ${gesture === 1 ? 'finger' : 'fingers'} steady…`);
    }
    return progress;
  }

  function frame(timestamp, run) {
    if (!active || run !== generation) return;
    if (timestamp - lastFrameAt >= FRAME_MS && video.readyState >= 2 && video.currentTime !== lastVideoTime) {
      if (timestamp - lastFrameAt > 320) {
        // A stalled/hidden feed does not count toward a stable hold.
        candidate = null;
        candidateSince = timestamp;
      }
      lastFrameAt = timestamp;
      lastVideoTime = video.currentTime;
      try {
        const result = detector.detectForVideo(video, timestamp);
        const hand = result.landmarks[0];
        const gesture = classifyGesture(hand, result.worldLandmarks?.[0], (video.videoWidth || 640) / (video.videoHeight || 480));
        const progress = trackGesture(gesture, Boolean(hand), timestamp);
        drawHand(hand, progress);
      } catch (error) {
        generation += 1;
        release();
        status('error', failureMessage(error));
        return;
      }
    }
    animation = requestAnimationFrame(next => frame(next, run));
  }

  async function startRun(run) {
    let ownDetector = null;
    let ownStream = null;
    const cancelled = () => disposed || run !== generation;
    try {
      if (!globalThis.isSecureContext || !navigator.mediaDevices?.getUserMedia) {
        status('error', 'Camera gestures need a supported browser on HTTPS. The preset buttons still work.');
        return false;
      }
      if (!hasWebGL()) {
        status('error', 'Camera gestures need WebGL, which is unavailable in this browser. The performance buttons still work.');
        return false;
      }
      status('loading', 'Loading hand tracking…');
      const { FilesetResolver, HandLandmarker } = await import(new URL('vision_bundle.mjs', VENDOR).href);
      if (cancelled()) return false;
      // The explicit classic-loader setting matches the pair copied by the vendor script.
      const files = await FilesetResolver.forVisionTasks(new URL('wasm', VENDOR).href, false);
      if (cancelled()) return false;
      const options = {
        baseOptions: { modelAssetPath: new URL('hand_landmarker.task', VENDOR).href, delegate: 'GPU' },
        runningMode: 'VIDEO',
        numHands: 1,
        minHandDetectionConfidence: 0.65,
        minHandPresenceConfidence: 0.65,
        minTrackingConfidence: 0.65,
      };
      const initialization = detectorInitialization.then(async () => {
        if (cancelled()) return null;
        try {
          return await HandLandmarker.createFromOptions(files, options);
        } catch (error) {
          if (cancelled()) return null;
          // Some devices cannot create a second GPU context alongside Three.js.
          return HandLandmarker.createFromOptions(files, {
            ...options, baseOptions: { ...options.baseOptions, delegate: 'CPU' },
          });
        }
      });
      detectorInitialization = initialization.then(() => undefined, () => undefined);
      ownDetector = await initialization;
      if (cancelled() || !ownDetector) {
        closeDetector(ownDetector);
        return false;
      }
      detector = ownDetector;
      status('loading', 'Waiting for camera access…');
      ownStream = await navigator.mediaDevices.getUserMedia({
        audio: false,
        video: { facingMode: 'user', width: { ideal: 640 }, height: { ideal: 480 } },
      });
      // Permission requests cannot be cancelled. Release a late stream immediately.
      if (cancelled()) {
        stopStream(ownStream);
        closeDetector(ownDetector);
        return false;
      }
      stream = ownStream;
      for (const track of ownStream.getVideoTracks()) {
        track.addEventListener('ended', () => {
          if (!cancelled()) {
            generation += 1;
            pending = null;
            release();
            status('error', 'The camera stopped. Enable camera gestures again to reconnect.');
          }
        }, { once: true });
      }
      video.muted = true;
      video.playsInline = true;
      video.autoplay = true;
      video.style.transform = 'scaleX(-1)';
      if (canvas) canvas.style.transform = 'none';
      video.srcObject = ownStream;
      await video.play();
      if (cancelled()) {
        stopStream(ownStream);
        closeDetector(ownDetector);
        return false;
      }
      resetPose();
      active = true;
      status('ready', 'Camera ready. Hold 1–5 fingers for a slot; close your fist for effects off.');
      animation = requestAnimationFrame(timestamp => frame(timestamp, run));
      return true;
    } catch (error) {
      stopStream(ownStream);
      closeDetector(ownDetector);
      if (!cancelled()) {
        release();
        status('error', failureMessage(error));
      }
      return false;
    }
  }

  function start() {
    if (disposed) return Promise.resolve(false);
    if (active) return Promise.resolve(true);
    if (pending) return pending;
    const run = ++generation;
    const operation = startRun(run);
    pending = operation;
    operation.finally(() => {
      if (run === generation) pending = null;
    });
    return operation;
  }

  function onVisibilityChange() {
    if (document.hidden && (active || pending)) stop();
  }

  function dispose() {
    if (disposed) return;
    disposed = true;
    stop();
    window.removeEventListener('pagehide', stop);
    document.removeEventListener('visibilitychange', onVisibilityChange);
    video.style.transform = originalTransform;
    if (canvas) canvas.style.transform = originalCanvasTransform || '';
  }

  window.addEventListener('pagehide', stop);
  document.addEventListener('visibilitychange', onVisibilityChange);
  return { start, stop, dispose, get active() { return active; } };
}
