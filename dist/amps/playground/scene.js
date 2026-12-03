import * as THREE from 'three';
import { OrbitControls } from '../../vendor/three/OrbitControls.js';

// A visual study of QUAD, not a simulation of an acoustic enclosure.
const FINISHES = {
  cream: { shell: '#eee4ce', edge: '#d7ccb5', accent: '#e85d2c', face: '#333a34' },
  ink: { shell: '#373e3b', edge: '#272f2b', accent: '#ef7548', face: '#202924' },
  sage: { shell: '#a5b399', edge: '#82967c', accent: '#df6237', face: '#303c35' },
};
const PRESET_LABELS = { clean: 'CLEAN', warm: 'WARM', fuzz: 'FUZZ', space: 'SPACE' };
const clamp = (v, lo = 0, hi = 1) => Math.max(lo, Math.min(hi, Number(v) || 0));

function roundedGeometry(w, h, d, radius = .08) {
  const r = Math.min(radius, w / 2, h / 2, d / 2);
  const g = new THREE.BoxGeometry(w, h, d, 8, 8, 6);
  const pos = g.attributes.position;
  const half = new THREE.Vector3(w / 2 - r, h / 2 - r, d / 2 - r);
  const p = new THREE.Vector3(), inner = new THREE.Vector3(), delta = new THREE.Vector3();
  for (let i = 0; i < pos.count; i++) {
    p.fromBufferAttribute(pos, i);
    inner.set(
      THREE.MathUtils.clamp(p.x, -half.x, half.x),
      THREE.MathUtils.clamp(p.y, -half.y, half.y),
      THREE.MathUtils.clamp(p.z, -half.z, half.z),
    );
    delta.subVectors(p, inner).normalize().multiplyScalar(r);
    p.copy(inner).add(delta);
    pos.setXYZ(i, p.x, p.y, p.z);
  }
  g.computeVertexNormals();
  return g;
}

function makeCanvasTexture(w, h) {
  const canvas = document.createElement('canvas');
  canvas.width = w;
  canvas.height = h;
  const ctx = canvas.getContext('2d');
  const texture = new THREE.CanvasTexture(canvas);
  texture.colorSpace = THREE.SRGBColorSpace;
  texture.anisotropy = 4;
  return { canvas, ctx, texture };
}

function paintLCD(ctx, state) {
  const { width: w, height: h } = ctx.canvas;
  ctx.fillStyle = '#b9cfa6';
  ctx.fillRect(0, 0, w, h);
  ctx.fillStyle = '#263d2b';
  ctx.font = '500 19px monospace';
  ctx.textAlign = 'center';
  ctx.fillText('NOW', w * .26, 24);
  ctx.fillText('NEXT', w * .74, 24);
  const isSlot = value => Number.isInteger(value) && value >= 1 && value <= 5;
  const current = state.bypass || state.presetSlot === 0 ? 'DRY'
    : isSlot(state.presetSlot) ? String(state.presetSlot).padStart(2, '0') : 'MIX';
  const queued = isSlot(state.queuedPresetSlot) ? String(state.queuedPresetSlot).padStart(2, '0') : '--';
  ctx.font = '700 46px monospace';
  ctx.fillText(current, w * .26, 71);
  ctx.fillText(queued, w * .74, 71);
  for (let i = 0; i < 4; i++) {
    ctx.fillStyle = state.playing && (Math.floor(state.beat || 1) - 1) % 4 === i ? '#263d2b' : '#8fa783';
    ctx.fillRect(w * .38 + i * 18, 87, 11, 5);
  }
}

function paintEffect(ctx, id, isB) {
  const w = ctx.canvas.width, h = ctx.canvas.height;
  ctx.fillStyle = '#111d1d';
  ctx.fillRect(0, 0, w, h);
  const color = isB ? '#6ac3cc' : '#f8b56a';
  ctx.lineWidth = 3;
  for (let i = 0; i < 4; i++) {
    ctx.strokeStyle = color;
    ctx.globalAlpha = 1 - i * .17;
    ctx.beginPath();
    ctx.arc(w / 2, h * .64, 15 + i * 11, Math.PI * 1.05, Math.PI * 1.95);
    ctx.stroke();
  }
  ctx.globalAlpha = 1;
  ctx.fillStyle = color;
  ctx.textAlign = 'center';
  ctx.font = '700 19px monospace';
  ctx.fillText(PRESET_LABELS[id] || String(id || (isB ? 'B' : 'A')).toUpperCase().slice(0, 6), w / 2, h - 12);
}

function initialState() {
  return { morph: .35, volume: .5, level: 0, beat: 0, playing: false, presetA: 'warm', presetB: 'space', queuedMorph: null, presetSlot: null, queuedPresetSlot: null, bypass: false };
}

/** Root's animation frame calls update(state); this module owns no animation loop. */
export async function createAmpScene(container, callbacks = {}) {
  let renderer;
  const canvas = document.createElement('canvas');
  try {
    const context = canvas.getContext('webgl2', { alpha: false, antialias: true, powerPreference: 'low-power' });
    if (!context) return createFlatScene(container, callbacks);
    renderer = new THREE.WebGLRenderer({ canvas, context, antialias: true });
  } catch (_) {
    return createFlatScene(container, callbacks);
  }
  const state = initialState();
  let finish = 'cream', disposed = false, lastScreen = '', lastEffects = '', dragging = null;
  let currentView = 'perspective', viewTouched = false;
  const reducedMotion = window.matchMedia('(prefers-reduced-motion: reduce)').matches;
  canvas.style.cssText = 'display:block;width:100%;height:100%;touch-action:none;outline:none';
  canvas.setAttribute('aria-label', 'QUAD amplifier. Drag to orbit; drag the orange slider to blend tones.');
  canvas.setAttribute('role', 'img');
  container.appendChild(canvas);
  renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 2));
  renderer.outputColorSpace = THREE.SRGBColorSpace;
  renderer.toneMapping = THREE.ACESFilmicToneMapping;
  renderer.toneMappingExposure = 1.2;
  renderer.shadowMap.enabled = true;
  renderer.shadowMap.type = THREE.PCFSoftShadowMap;

  const scene = new THREE.Scene();
  scene.background = new THREE.Color('#eceee6');
  scene.fog = new THREE.Fog('#eceee6', 14, 31);
  const camera = new THREE.PerspectiveCamera(35, 1, .05, 65);
  const controls = new OrbitControls(camera, canvas);
  controls.enableDamping = true;
  controls.dampingFactor = .09;
  controls.enablePan = false;
  controls.minDistance = 5.9;
  controls.maxDistance = 17;
  controls.minPolarAngle = .3;
  controls.maxPolarAngle = Math.PI * .49;
  controls.target.set(0, 1.92, 0);
  controls.addEventListener('start', () => { viewTouched = true; });

  scene.add(new THREE.HemisphereLight('#fff9e8', '#8c9a8b', 2.7));
  const key = new THREE.DirectionalLight('#fff6e4', 3.2);
  key.position.set(-3.5, 8, 5);
  key.castShadow = true;
  key.shadow.mapSize.set(1536, 1536);
  Object.assign(key.shadow.camera, { left: -5, right: 5, top: 6, bottom: -5, near: .1, far: 20 });
  key.shadow.bias = -.0002;
  key.shadow.normalBias = .025;
  key.shadow.radius = 4;
  key.target.position.set(0, 1, 0);
  scene.add(key, key.target);
  const fill = new THREE.DirectionalLight('#dce7f4', 1.3);
  fill.position.set(5, 5, -4);
  scene.add(fill);

  const mat = (color, roughness = .6, metalness = 0) => new THREE.MeshStandardMaterial({ color, roughness, metalness });
  const materials = {
    shell: mat(FINISHES.cream.shell, .47, .10),
    edge: mat(FINISHES.cream.edge, .55, .07),
    accent: mat(FINISHES.cream.accent, .35, .17),
    face: mat(FINISHES.cream.face, .57, .16),
    black: mat('#17201c', .86),
    rubber: mat('#303832', .97),
    cone: mat('#354039', .9),
    metal: mat('#b7bcb0', .28, .78),
    darkMetal: mat('#707b71', .32, .65),
    dialFace: mat('#d5d8ca', .28, .68),
    screenRim: mat('#17291f', .5, .05),
  };
  const amp = new THREE.Group();
  scene.add(amp);
  const addMesh = (geometry, material, x, y, z, parent = amp) => {
    const mesh = new THREE.Mesh(geometry, material);
    mesh.position.set(x, y, z);
    mesh.castShadow = true;
    mesh.receiveShadow = true;
    parent.add(mesh);
    return mesh;
  };
  const box = (w, h, d, radius, material, x, y, z, parent) => addMesh(roundedGeometry(w, h, d, radius), material, x, y, z, parent);
  const disc = (r, d, material, x, y, z, parent) => {
    const mesh = addMesh(new THREE.CylinderGeometry(r, r, d, 48), material, x, y, z, parent);
    mesh.rotation.x = Math.PI / 2;
    return mesh;
  };
  const flatLabel = (text, w, h, x, y, z, color = '#d6d8c8', font = '600 35px sans-serif') => {
    const label = makeCanvasTexture(640, Math.max(70, Math.round(640 * h / w)));
    label.ctx.clearRect(0, 0, label.canvas.width, label.canvas.height);
    label.ctx.fillStyle = color;
    label.ctx.font = font;
    label.ctx.textAlign = 'center';
    label.ctx.textBaseline = 'middle';
    label.ctx.fillText(text, label.canvas.width / 2, label.canvas.height / 2);
    const mesh = addMesh(new THREE.PlaneGeometry(w, h), new THREE.MeshBasicMaterial({ map: label.texture, transparent: true, depthWrite: false, toneMapped: false }), x, y, z);
    mesh.castShadow = false;
    return mesh;
  };

  // Soft shell and a slightly recessed removable front fascia.
  const cabinet = box(2.95, 3.22, 1.44, .20, materials.shell, 0, 1.82, 0);
  box(2.79, 3.04, .12, .055, materials.edge, 0, 1.81, .705);
  box(2.72, 2.98, .10, .045, materials.shell, 0, 1.81, .774);
  for (const x of [-1.02, 1.02]) for (const z of [-.43, .43]) {
    box(.42, .17, .40, .06, materials.rubber, x, .14, z);
    box(.36, .065, .35, .027, materials.metal, x, .235, z);
  }
  // Rear panel, vents, input sockets, and little service screws reward orbiting.
  box(2.48, 2.63, .065, .032, materials.face, 0, 1.77, -.741);
  for (let i = 0; i < 8; i++) box(1.83, .045, .025, .01, materials.black, 0, 2.20 + i * .075, -.787);
  const rearText = flatLabel('QUAD  /  ENORMOUS BRAIN', 1.82, .22, 0, 1.90, -.786, '#c8c9b8', '600 41px sans-serif');
  rearText.rotation.y = Math.PI;
  for (const x of [-.7, 0, .7]) {
    disc(.105, .04, materials.metal, x, 1.32, -.80);
    disc(.064, .046, materials.black, x, 1.32, -.83);
  }
  for (const x of [-1.12, 1.12]) for (const y of [.60, 2.91]) {
    disc(.035, .018, materials.metal, x, y, -.79);
  }
  for (const side of [-1, 1]) {
    const sideBolt = disc(.15, .07, materials.metal, side * 1.48, 3.10, 0);
    sideBolt.rotation.x = 0;
    sideBolt.rotation.z = Math.PI / 2;
    for (let i = 0; i < 8; i++) box(.016, .035, .75, .006, materials.edge, side * 1.478, 1.20 + i * .105, 0);
  }

  // Four slotted circular grilles. The dark cones sit behind physical cream ribs.
  const cones = [];
  for (const x of [-.67, .67]) for (const y of [.91, 1.99]) {
    disc(.572, .035, materials.edge, x, y, .844);
    disc(.534, .030, materials.black, x, y, .867);
    const cone = disc(.463, .03, materials.cone, x, y, .884);
    cones.push(cone);
    const surround = addMesh(new THREE.TorusGeometry(.397, .025, 8, 48), materials.rubber, x, y, .907);
    surround.castShadow = false;
    const dustcap = addMesh(new THREE.SphereGeometry(.16, 24, 16), materials.black, x, y, .882);
    dustcap.scale.z = .24;
    for (let row = -7; row <= 7; row++) {
      const dy = row * .068;
      const width = 2 * Math.sqrt(Math.max(0, .534 ** 2 - dy ** 2));
      box(width, .035, .055, .015, materials.shell, x, y + dy, .948);
    }
    const rim = addMesh(new THREE.TorusGeometry(.554, .016, 8, 64), materials.shell, x, y, .930);
    rim.castShadow = false;
  }
  // Small front camera aperture echoes the camera-controlled hardware concept.
  disc(.080, .046, materials.metal, 0, 1.45, .85);
  disc(.054, .05, materials.black, 0, 1.45, .882);
  const lens = disc(.028, .012, mat('#304c50', .15, .4), 0, 1.45, .916);
  lens.castShadow = false;

  const panelY = 2.94;
  box(2.60, .71, .105, .045, materials.metal, 0, panelY, .850);
  box(2.53, .65, .055, .026, materials.face, 0, panelY, .916);
  for (const x of [-1.19, 1.19]) for (const y of [2.67, 3.21]) {
    disc(.030, .018, materials.metal, x, y, .953);
    const screwLine = box(.025, .004, .008, .002, materials.darkMetal, x, y, .967);
    screwLine.rotation.z = .5;
  }
  flatLabel('QUAD', .44, .12, -1.0, 3.21, .952, '#eee4ce', '700 87px sans-serif');
  flatLabel('ENORMOUS BRAIN', .71, .08, .28, 3.21, .952, '#a7b1a4', '600 39px sans-serif');

  // LCD and effect screens update only when their displayed values change.
  const lcd = makeCanvasTexture(256, 104);
  box(1.01, .38, .045, .018, materials.screenRim, -.71, 3.015, .968);
  const lcdMesh = addMesh(new THREE.PlaneGeometry(.93, .308), new THREE.MeshBasicMaterial({ map: lcd.texture, toneMapped: false }), -.71, 3.015, .995);
  lcdMesh.castShadow = false;
  const effectA = makeCanvasTexture(128, 110), effectB = makeCanvasTexture(128, 110);
  for (const [x, texture] of [[-1.04, effectA.texture], [1.04, effectB.texture]]) {
    box(.32, .255, .032, .015, materials.black, x, 2.704, .97);
    const screen = addMesh(new THREE.PlaneGeometry(.28, .225), new THREE.MeshBasicMaterial({ map: texture, toneMapped: false }), x, 2.704, .990);
    screen.castShadow = false;
  }
  const hitTargets = [];
  const presetKeys = [];
  for (let i = 0; i < 5; i++) {
    const x = -.085 + i * .14;
    box(.127, .185, .025, .018, materials.black, x, 3.012, .963);
    const button = box(.112, .146, .085, .018, materials.shell.clone(), x, 3.027, 1.005);
    button.userData.control = 'preset';
    button.userData.preset = i;
    presetKeys.push(button);
    hitTargets.push(button);
    flatLabel(String(i + 1), .08, .095, x, 3.031, 1.052, '#303d31', '700 540px sans-serif');
  }

  const knob = new THREE.Group();
  knob.position.set(.90, 3.03, 1.01);
  amp.add(knob);
  disc(.246, .08, materials.darkMetal, 0, 0, -.025, knob);
  const knobBody = disc(.221, .14, materials.metal, 0, 0, .045, knob);
  knobBody.userData.control = 'volume';
  hitTargets.push(knobBody);
  for (let i = 0; i < 32; i++) {
    const angle = i * Math.PI / 16;
    const ridge = box(.011, .026, .11, .003, materials.darkMetal, Math.sin(angle) * .218, Math.cos(angle) * .218, .041, knob);
    ridge.rotation.z = -angle;
  }
  const dialCap = disc(.205, .022, materials.dialFace, 0, 0, .123, knob);
  dialCap.userData.control = 'volume';
  hitTargets.push(dialCap);
  box(.020, .105, .015, .007, materials.accent, 0, .117, .143, knob);
  // A recessed horizontal slot plus an orange moving carriage, both draggable.
  box(1.66, .074, .025, .025, materials.black, 0, 2.708, .97);
  box(1.54, .017, .009, .004, materials.darkMetal, 0, 2.709, .988);
  const carriage = box(.33, .145, .098, .025, materials.accent, -.21, 2.71, 1.02);
  for (const dx of [-.075, 0, .075]) box(.007, .097, .008, .002, materials.edge, dx, 0, .054, carriage);
  carriage.userData.control = 'morph';
  hitTargets.push(carriage);
  const railHit = addMesh(new THREE.PlaneGeometry(1.78, .28), new THREE.MeshBasicMaterial({ transparent: true, opacity: 0, depthWrite: false }), 0, 2.71, 1.08);
  railHit.userData.control = 'morph';
  railHit.castShadow = false;
  hitTargets.push(railHit);
  flatLabel('A', .08, .06, -.77, 2.592, .89, '#4f584b', '700 150px sans-serif');
  flatLabel('B', .08, .06, .77, 2.592, .89, '#4f584b', '700 150px sans-serif');
  flatLabel('MORPH', .40, .06, 0, 2.592, .89, '#4f584b', '600 69px sans-serif');

  const indicatorMaterial = new THREE.MeshStandardMaterial({ color: '#92a881', emissive: '#6aa363', emissiveIntensity: .04, roughness: .45 });
  const indicator = disc(.025, .016, indicatorMaterial, -.05, 3.18, .964);
  indicator.castShadow = false;

  const handleCurve = new THREE.CurvePath();
  handleCurve.add(new THREE.LineCurve3(new THREE.Vector3(-1.53, 3.10, 0), new THREE.Vector3(-1.53, 3.70, 0)));
  handleCurve.add(new THREE.CubicBezierCurve3(new THREE.Vector3(-1.53, 3.70, 0), new THREE.Vector3(-1.53, 3.94, 0), new THREE.Vector3(-1.41, 4.02, 0), new THREE.Vector3(-1.19, 4.02, 0)));
  handleCurve.add(new THREE.LineCurve3(new THREE.Vector3(-1.19, 4.02, 0), new THREE.Vector3(1.19, 4.02, 0)));
  handleCurve.add(new THREE.CubicBezierCurve3(new THREE.Vector3(1.19, 4.02, 0), new THREE.Vector3(1.41, 4.02, 0), new THREE.Vector3(1.53, 3.94, 0), new THREE.Vector3(1.53, 3.70, 0)));
  handleCurve.add(new THREE.LineCurve3(new THREE.Vector3(1.53, 3.70, 0), new THREE.Vector3(1.53, 3.10, 0)));
  addMesh(new THREE.TubeGeometry(handleCurve, 100, .049, 12, false), materials.accent, 0, 0, 0);
  box(1.32, .12, .13, .045, materials.accent, 0, 4.014, 0);

  const ground = addMesh(new THREE.PlaneGeometry(90, 90), mat('#e5e9df', .95), 0, 0, 0, scene);
  ground.rotation.x = -Math.PI / 2;
  ground.castShadow = false;
  const grid = new THREE.Group();
  scene.add(grid);
  const gridMaterial = new THREE.MeshBasicMaterial({ color: '#99a58e', transparent: true, opacity: .24, depthWrite: false });
  for (let i = -16; i <= 16; i++) {
    const width = i % 4 === 0 ? .018 : .010;
    const a = addMesh(new THREE.PlaneGeometry(width, 24), gridMaterial, i * .75, .008, 0, grid);
    a.rotation.x = -Math.PI / 2;
    a.castShadow = false;
    const b = addMesh(new THREE.PlaneGeometry(24, width), gridMaterial, 0, .008, i * .75, grid);
    b.rotation.x = -Math.PI / 2;
    b.castShadow = false;
  }
  // Wide contact shadow remains soft on renderers with conservative shadow settings.
  const shadowTex = makeCanvasTexture(256, 256);
  const gradient = shadowTex.ctx.createRadialGradient(128, 128, 15, 128, 128, 126);
  gradient.addColorStop(0, '#25302170');
  gradient.addColorStop(.45, '#25302135');
  gradient.addColorStop(1, '#25302100');
  shadowTex.ctx.fillStyle = gradient;
  shadowTex.ctx.fillRect(0, 0, 256, 256);
  shadowTex.texture.needsUpdate = true;
  const shadow = addMesh(new THREE.PlaneGeometry(5.2, 3.6), new THREE.MeshBasicMaterial({ map: shadowTex.texture, transparent: true, depthWrite: false }), .1, .014, .05, scene);
  shadow.rotation.x = -Math.PI / 2;
  shadow.castShadow = false;

  function setView(view = 'perspective') {
    currentView = ['front', 'back', 'perspective'].includes(view) ? view : 'perspective';
    // Flush orbit inertia before moving to an explicit view.
    controls.enableDamping = false;
    controls.update();
    const ratio = Math.max(.25, container.clientWidth / Math.max(1, container.clientHeight));
    const fit = Math.max(1, .96 / ratio);
    const offset = currentView === 'front' ? new THREE.Vector3(0, .5, 8.7)
      : currentView === 'back' ? new THREE.Vector3(-3.8, 1.6, -8.0)
        : new THREE.Vector3(4.6, 2.0, 7.6);
    controls.target.set(0, 1.94, 0);
    camera.position.copy(controls.target).add(offset.multiplyScalar(fit));
    controls.update();
    controls.enableDamping = true;
    viewTouched = false;
    render();
  }
  function resize() {
    if (disposed) return;
    const w = Math.max(1, container.clientWidth), h = Math.max(1, container.clientHeight);
    renderer.setSize(w, h, false);
    camera.aspect = w / h;
    camera.updateProjectionMatrix();
    if (!viewTouched) setView(currentView);
    else render();
  }
  const resizeObserver = new ResizeObserver(resize);
  resizeObserver.observe(container);

  const raycaster = new THREE.Raycaster(), pointer = new THREE.Vector2();
  const dragPlane = new THREE.Plane(new THREE.Vector3(0, 0, 1), -1.08), dragPoint = new THREE.Vector3();
  function ray(event) {
    const rect = canvas.getBoundingClientRect();
    pointer.set((event.clientX - rect.left) / rect.width * 2 - 1, -(event.clientY - rect.top) / rect.height * 2 + 1);
    raycaster.setFromCamera(pointer, camera);
  }
  function hitControl() {
    const hit = raycaster.intersectObjects(hitTargets, false)[0];
    if (!hit) return null;
    // Orbiting to the rear must not make front controls clickable through the shell.
    const cover = raycaster.intersectObject(cabinet, false)[0];
    return cover && cover.distance < hit.distance - .001 ? null : hit;
  }
  function dragMorph(event) {
    ray(event);
    if (raycaster.ray.intersectPlane(dragPlane, dragPoint)) {
      state.morph = clamp((dragPoint.x + .67) / 1.34);
      callbacks.onMorph?.(state.morph);
      render();
    }
  }
  function onPointerDown(event) {
    if (event.button !== 0 || disposed) return;
    ray(event);
    const hit = hitControl();
    if (!hit) return;
    // Physical controls should not also orbit the camera.
    event.stopImmediatePropagation();
    event.preventDefault();
    controls.enabled = false;
    const type = hit.object.userData.control;
    dragging = { type, id: event.pointerId, y: event.clientY, volume: state.volume };
    canvas.setPointerCapture(event.pointerId);
    if (type === 'preset') callbacks.onSelectPreset?.(hit.object.userData.preset);
    if (type === 'morph') dragMorph(event);
  }
  function onPointerMove(event) {
    if (disposed) return;
    if (!dragging) {
      ray(event);
      const hit = hitControl();
      canvas.style.cursor = hit ? (hit.object.userData.control === 'morph' ? 'ew-resize' : hit.object.userData.control === 'volume' ? 'ns-resize' : 'pointer') : 'grab';
      return;
    }
    if (event.pointerId !== dragging.id) return;
    event.stopImmediatePropagation();
    event.preventDefault();
    if (dragging.type === 'morph') dragMorph(event);
    if (dragging.type === 'volume') {
      state.volume = clamp(dragging.volume + (dragging.y - event.clientY) / 180);
      callbacks.onVolume?.(state.volume);
      render();
    }
  }
  function onPointerUp(event) {
    if (!dragging || event.pointerId !== dragging.id) return;
    event.stopImmediatePropagation();
    dragging = null;
    controls.enabled = true;
    if (canvas.hasPointerCapture(event.pointerId)) canvas.releasePointerCapture(event.pointerId);
  }
  canvas.addEventListener('pointerdown', onPointerDown, true);
  canvas.addEventListener('pointermove', onPointerMove, true);
  canvas.addEventListener('pointerup', onPointerUp, true);
  canvas.addEventListener('pointercancel', onPointerUp, true);
  canvas.addEventListener('lostpointercapture', onPointerUp, true);

  function render() {
    if (disposed) return;
    carriage.position.x = -.67 + clamp(state.morph) * 1.34;
    knob.rotation.z = 2.25 - clamp(state.volume) * 4.5;
    const screenKey = [state.presetSlot, state.queuedPresetSlot, state.bypass, state.playing, Math.floor(state.beat || 0)].join(':');
    if (screenKey !== lastScreen) {
      paintLCD(lcd.ctx, state);
      lcd.texture.needsUpdate = true;
      lastScreen = screenKey;
    }
    for (let i = 0; i < presetKeys.length; i++) {
      presetKeys[i].material.color.set(FINISHES[finish][!state.bypass && state.presetSlot === i + 1 ? 'accent' : 'shell']);
    }
    const effectKey = `${state.presetA}:${state.presetB}`;
    if (effectKey !== lastEffects) {
      paintEffect(effectA.ctx, state.presetA, false);
      paintEffect(effectB.ctx, state.presetB, true);
      effectA.texture.needsUpdate = effectB.texture.needsUpdate = true;
      lastEffects = effectKey;
    }
    const energy = state.playing ? clamp(state.level * 3) : 0;
    for (const cone of cones) cone.position.z = .884 + (reducedMotion ? 0 : energy * .022);
    indicatorMaterial.emissiveIntensity = state.playing ? .8 + energy : .04;
    controls.update();
    renderer.render(scene, camera);
  }
  resize();
  setView('perspective');

  return {
    renderer: 'webgl',
    setMorph(value) { state.morph = clamp(value); render(); },
    setAppearance(value) {
      if (!FINISHES[value]) return;
      finish = value;
      for (const part of ['shell', 'edge', 'accent', 'face']) materials[part].color.set(FINISHES[finish][part]);
      render();
    },
    setView,
    setGrid(value) { grid.visible = Boolean(value); render(); },
    update(next = {}) {
      for (const key of ['level', 'playing', 'morph', 'volume', 'beat', 'presetA', 'presetB', 'queuedMorph', 'presetSlot', 'queuedPresetSlot', 'bypass']) {
        if (Object.hasOwn(next, key)) state[key] = next[key];
      }
      render();
    },
    dispose() {
      if (disposed) return;
      disposed = true;
      resizeObserver.disconnect();
      controls.dispose();
      canvas.removeEventListener('pointerdown', onPointerDown, true);
      canvas.removeEventListener('pointermove', onPointerMove, true);
      canvas.removeEventListener('pointerup', onPointerUp, true);
      canvas.removeEventListener('pointercancel', onPointerUp, true);
      canvas.removeEventListener('lostpointercapture', onPointerUp, true);
      const geometries = new Set(), mats = new Set(), textures = new Set();
      scene.traverse(object => {
        if (object.geometry) geometries.add(object.geometry);
        for (const material of (Array.isArray(object.material) ? object.material : [object.material])) {
          if (!material) continue;
          mats.add(material);
          for (const value of Object.values(material)) if (value?.isTexture) textures.add(value);
        }
      });
      geometries.forEach(g => g.dispose());
      textures.forEach(t => t.dispose());
      mats.forEach(m => m.dispose());
      renderer.dispose();
      renderer.forceContextLoss();
      canvas.remove();
    },
  };
}

// A deliberate, interactive illustration for browsers without WebGL.
function createFlatScene(container, callbacks) {
  const canvas = document.createElement('canvas');
  canvas.style.cssText = 'display:block;width:100%;height:100%;touch-action:none';
  canvas.setAttribute('aria-label', 'QUAD amplifier illustration. Drag its orange slider to blend tones.');
  canvas.setAttribute('role', 'img');
  container.appendChild(canvas);
  const ctx = canvas.getContext('2d');
  let state = initialState(), finish = 'cream', grid = true, view = 'perspective', disposed = false, drag = null;
  let scale = 1, originX = 0, originY = 0, width = 1, height = 1;
  const lcd = document.createElement('canvas');
  lcd.width = 256; lcd.height = 104;
  const lcdCtx = lcd.getContext('2d');
  const roundRect = (x, y, w, h, radius, fill, stroke) => {
    ctx.beginPath(); ctx.roundRect(x, y, w, h, radius);
    if (fill) { ctx.fillStyle = fill; ctx.fill(); }
    if (stroke) { ctx.strokeStyle = stroke; ctx.lineWidth = .012; ctx.stroke(); }
  };
  function draw() {
    if (disposed || !ctx) return;
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.fillStyle = '#eceee6'; ctx.fillRect(0, 0, width, height);
    scale = Math.min(width / 4.55, height / 4.85);
    originX = width * .50; originY = height * .89;
    if (grid) {
      ctx.strokeStyle = '#ccd3c3'; ctx.lineWidth = 1;
      for (let i = -14; i <= 14; i++) {
        ctx.beginPath(); ctx.moveTo(originX + i * 30, height * .48); ctx.lineTo(originX + i * 90, height); ctx.stroke();
      }
      for (let i = 0; i < 10; i++) {
        const y = height * .48 + (i / 10) ** 1.7 * height * .52;
        ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(width, y); ctx.stroke();
      }
    }
    ctx.save(); ctx.translate(originX, originY); ctx.scale(scale, scale);
    const p = FINISHES[finish];
    const shade = ctx.createRadialGradient(.1, .1, .1, .1, .1, 2.1);
    shade.addColorStop(0, '#35442b42'); shade.addColorStop(1, '#35442b00');
    ctx.save(); ctx.scale(1, .22); ctx.fillStyle = shade; ctx.fillRect(-2.3, -2.3, 4.6, 4.6); ctx.restore();
    for (const x of [-1.05, .90]) roundRect(x - .18, -.22, .4, .18, .06, '#454c42');
    if (view === 'perspective') roundRect(-1.32, -3.34, 3.04, 3.14, .22, p.edge);
    roundRect(-1.48, -3.42, 2.96, 3.2, .20, p.shell, p.edge);
    ctx.strokeStyle = p.accent; ctx.lineWidth = .078; ctx.lineJoin = 'round';
    ctx.beginPath(); ctx.moveTo(-1.54, -3.12); ctx.lineTo(-1.54, -3.73); ctx.quadraticCurveTo(-1.54, -4.03, -1.22, -4.03);
    ctx.lineTo(1.22, -4.03); ctx.quadraticCurveTo(1.54, -4.03, 1.54, -3.73); ctx.lineTo(1.54, -3.12); ctx.stroke();
    if (view === 'back') {
      roundRect(-1.25, -3.08, 2.5, 2.55, .09, p.face);
      for (let i = 0; i < 8; i++) roundRect(-.93, -2.89 + i * .09, 1.86, .045, .02, '#14221b');
      ctx.fillStyle = '#e7e8da'; ctx.textAlign = 'center'; ctx.font = 'bold .16px sans-serif'; ctx.fillText('QUAD / ENORMOUS BRAIN', 0, -1.9);
      for (const x of [-.7, 0, .7]) { ctx.beginPath(); ctx.arc(x, -1.35, .12, 0, Math.PI * 2); ctx.fillStyle = '#afb5a6'; ctx.fill(); ctx.beginPath(); ctx.arc(x, -1.35, .07, 0, Math.PI * 2); ctx.fillStyle = '#111e16'; ctx.fill(); }
    } else {
      for (const x of [-.67, .67]) for (const y of [-.91, -1.99]) {
        ctx.beginPath(); ctx.arc(x, y, .565, 0, Math.PI * 2); ctx.fillStyle = p.edge; ctx.fill();
        ctx.beginPath(); ctx.arc(x, y, .535, 0, Math.PI * 2); ctx.fillStyle = '#28332b'; ctx.fill();
        ctx.beginPath(); ctx.arc(x, y, .39, 0, Math.PI * 2); ctx.strokeStyle = '#455047'; ctx.lineWidth = .04; ctx.stroke();
        for (let i = -7; i <= 7; i++) {
          const dy = i * .068, half = Math.sqrt(Math.max(0, .534 ** 2 - dy ** 2));
          roundRect(x - half, y + dy - .018, half * 2, .036, .015, p.shell);
        }
      }
      roundRect(-1.30, -3.29, 2.60, .71, .05, p.face, '#9ca596');
      ctx.fillStyle = p.shell; ctx.textAlign = 'left'; ctx.font = 'bold .115px sans-serif'; ctx.fillText('QUAD', -1.18, -3.19);
      roundRect(-1.20, -3.18, 1.0, .37, .02, '#182b1f');
      paintLCD(lcdCtx, state); ctx.drawImage(lcd, -1.16, -3.15, .92, .30);
      for (let i = 0; i < 5; i++) {
        const x = -.085 + i * .14, selected = !state.bypass && state.presetSlot === i + 1;
        roundRect(x - .0635, -3.115, .127, .185, .018, '#17201c');
        roundRect(x - .056, -3.10, .112, .146, .018, selected ? p.accent : p.shell);
        ctx.fillStyle = '#303d31'; ctx.textAlign = 'center'; ctx.font = 'bold .083px sans-serif'; ctx.fillText(String(i + 1), x, -2.995);
      }
      ctx.save(); ctx.translate(.90, -3.03); ctx.rotate(-2.25 + state.volume * 4.5);
      const metal = ctx.createLinearGradient(-.2, -.2, .2, .2); metal.addColorStop(0, '#f0f0dd'); metal.addColorStop(.5, '#a4ad9e'); metal.addColorStop(1, '#d9ddcf');
      ctx.beginPath(); ctx.arc(0, 0, .225, 0, Math.PI * 2); ctx.fillStyle = metal; ctx.fill(); roundRect(-.012, -.18, .024, .12, .008, p.accent); ctx.restore();
      roundRect(-.79, -2.75, 1.58, .055, .02, '#101e16');
      roundRect(-.67 + state.morph * 1.34 - .165, -2.79, .33, .145, .025, p.accent);
      for (const [x, label, color] of [[-1.06, state.presetA, '#f6b36a'], [1.06, state.presetB, '#72c1c6']]) {
        roundRect(x - .15, -2.82, .30, .24, .015, '#14221c');
        ctx.beginPath(); ctx.arc(x, -2.66, .093, Math.PI * 1.1, Math.PI * 1.9); ctx.strokeStyle = color; ctx.lineWidth = .018; ctx.stroke();
        ctx.fillStyle = color; ctx.textAlign = 'center'; ctx.font = 'bold .062px monospace'; ctx.fillText(PRESET_LABELS[label] || 'TONE', x, -2.61);
      }
      ctx.beginPath(); ctx.arc(0, -1.45, .07, 0, Math.PI * 2); ctx.fillStyle = '#142019'; ctx.fill();
    }
    ctx.restore();
  }
  function resize() {
    width = Math.max(1, container.clientWidth); height = Math.max(1, container.clientHeight);
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    canvas.width = Math.round(width * dpr); canvas.height = Math.round(height * dpr);
    draw();
  }
  function position(event) {
    const rect = canvas.getBoundingClientRect();
    return { x: (event.clientX - rect.left - originX) / scale, y: -(event.clientY - rect.top - originY) / scale };
  }
  function pointerDown(event) {
    if (view === 'back' || event.button !== 0) return;
    const p = position(event);
    if (Math.abs(p.x) < .92 && Math.abs(p.y - 2.71) < .18) drag = { type: 'morph', id: event.pointerId };
    else if (Math.hypot(p.x - .90, p.y - 3.03) < .3) drag = { type: 'volume', id: event.pointerId, y: event.clientY, volume: state.volume };
    else if (p.y > 2.92 && p.y < 3.13 && p.x > -.155 && p.x < .545) callbacks.onSelectPreset?.(Math.min(4, Math.max(0, Math.round((p.x + .085) / .14))));
    if (drag) { event.preventDefault(); canvas.setPointerCapture(event.pointerId); pointerMove(event); }
  }
  function pointerMove(event) {
    if (!drag || event.pointerId !== drag.id) return;
    if (drag.type === 'morph') { state.morph = clamp((position(event).x + .67) / 1.34); callbacks.onMorph?.(state.morph); }
    else { state.volume = clamp(drag.volume + (drag.y - event.clientY) / 180); callbacks.onVolume?.(state.volume); }
    draw();
  }
  function pointerUp(event) {
    if (!drag || drag.id !== event.pointerId) return;
    if (canvas.hasPointerCapture(event.pointerId)) canvas.releasePointerCapture(event.pointerId);
    drag = null;
  }
  canvas.addEventListener('pointerdown', pointerDown);
  canvas.addEventListener('pointermove', pointerMove);
  canvas.addEventListener('pointerup', pointerUp);
  canvas.addEventListener('pointercancel', pointerUp);
  canvas.addEventListener('lostpointercapture', pointerUp);
  const observer = new ResizeObserver(resize);
  observer.observe(container);
  resize();
  return {
    renderer: '2d',
    setMorph(value) { state.morph = clamp(value); draw(); },
    setAppearance(value) { if (FINISHES[value]) finish = value; draw(); },
    setView(value) { view = value; draw(); },
    setGrid(value) { grid = Boolean(value); draw(); },
    update(next = {}) { state = { ...state, ...next }; draw(); },
    dispose() {
      disposed = true; observer.disconnect();
      canvas.removeEventListener('pointerdown', pointerDown);
      canvas.removeEventListener('pointermove', pointerMove);
      canvas.removeEventListener('pointerup', pointerUp);
      canvas.removeEventListener('pointercancel', pointerUp);
      canvas.removeEventListener('lostpointercapture', pointerUp);
      canvas.remove();
    },
  };
}
