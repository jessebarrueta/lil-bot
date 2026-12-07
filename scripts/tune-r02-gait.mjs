import {readFile,writeFile} from 'node:fs/promises';
import loadMujoco from '@mujoco/mujoco';
import {Simulation} from '../dist/simulation.js';

const root = new URL('../', import.meta.url);
const mj = await loadMujoco({wasmBinary: await readFile(new URL('node_modules/@mujoco/mujoco/mujoco.wasm', root))});
mj.FS.mkdir('/robot');
mj.FS.mkdir('/robot/meshes');
const files = JSON.parse(await readFile(new URL('dist/assets/files.json', root), 'utf8'));
for (const f of files) {
  mj.FS.writeFile('/robot/' + f, new Uint8Array(await readFile(new URL('dist/assets/' + f, root))));
}
mj.FS.writeFile('/robot/robot.xml', await readFile(new URL('dist/assets/robot.xml', root), 'utf8'));
const model = mj.MjModel.from_xml_path('/robot/robot.xml');
const gaits = JSON.parse(await readFile(new URL('dist/assets/gaits.json', root), 'utf8'));

// Deterministic PRNG for reproducible tuning
let seed = 4201337;
const rand = () => { seed = (seed * 1664525 + 1013904223) >>> 0; return seed / 4294967296; };
const randn = () => (rand() + rand() + rand() - 1.5) * 1.15;

const sim = new Simulation(mj, model, gaits);

function evaluate(params, steps = 2500) {
  sim.gaits[0] = {...gaits[0], params};
  let score = 0;
  const dirs = [['forward', 1, 0], ['left', 1, -1], ['right', 1, 1], ['backward', -1, 0]];
  const res = [];
  for (const [name, drive, turn] of dirs) {
    sim.select(gaits[0].id);
    sim.drive = drive;
    sim.turn = turn;
    let maxPitch = 0, maxRoll = 0;
    for (let i = 0; i < steps && !sim.fallen; i++) {
      sim.step();
      if (i % 50 === 0) {
        const m = sim.metrics;
        maxPitch = Math.max(maxPitch, Math.abs(m.pitch));
        maxRoll = Math.max(maxRoll, Math.abs(m.roll));
      }
    }
    const [w, x, y, z] = sim.data.qpos.slice(3, 7);
    const heading = Math.atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z)) * 180 / Math.PI;
    const m = sim.metrics;
    const ok = !sim.fallen;
    res.push({name, ok, x: sim.data.qpos[0], dist: m.distance, heading, time: m.time, maxPitch, maxRoll});
    score += ok ? 25 : m.time * 2.5;
    if (ok) {
      // Reward clean upright posture and steady progress in the intended direction
      score -= (maxPitch * 4 + maxRoll * 2);
      if (name === 'forward') score += Math.min(Math.max(sim.data.qpos[0], -0.2), 0.6) * 20;
      if (name === 'backward') score += Math.min(Math.max(-sim.data.qpos[0], -0.2), 0.6) * 20;
      if (name === 'left' || name === 'right') score += Math.min(m.distance, 0.5) * 10;
    }
  }
  const [fwd, left, right, back] = res;
  if (fwd.ok && left.ok && right.ok) {
    const dL = Math.abs(left.heading - fwd.heading);
    const dR = Math.abs(right.heading - fwd.heading);
    const spread = Math.abs(left.heading - right.heading);
    score += Math.min(dL, 25) * 0.25 + Math.min(dR, 25) * 0.25 + Math.min(spread, 45) * 0.25;
  }
  return {score, res};
}

// Seed candidates: stock gait + upright-biased variants (reduces forward nose-dive on shorter legs)
const base = gaits[0].params.slice();
const seeds = [
  base,
  base.map((v, i) => i === 1 ? -0.02 : i === 2 ? -0.14 : i === 3 ? v * 0.7 : v),
  base.map((v, i) => i === 1 ? -0.06 : i === 2 ? -0.10 : i === 3 ? v * 0.6 : i === 7 ? v * 0.7 : v),
  base.map((v, i) => i === 0 ? 0.42 : i === 1 ? -0.04 : i === 2 ? -0.16 : i === 11 ? v * 0.8 : v),
  base.map((v, i) => i === 1 ? 0.0 : i === 2 ? -0.18 : i === 14 ? -0.35 : i === 15 ? -0.10 : v),
  base.map((v, i) => i === 1 ? -0.08 : i === 2 ? -0.08 : i === 3 ? 0.08 : i === 8 ? 0.12 : i === 14 ? -0.30 : v),
];

let best = base;
let bestEval = evaluate(best, 2500);
for (const s of seeds) {
  const ev = evaluate(s, 2500);
  if (ev.score > bestEval.score) { best = s; bestEval = ev; }
}
const fmt = res => res.map(r => `${r.name}:${r.ok ? 'OK' : 'FALL@' + r.time.toFixed(1) + 's'}(x=${r.x.toFixed(2)},d=${r.dist.toFixed(2)},hdg=${r.heading.toFixed(1)})`).join(' ');
console.log('Best seed:', bestEval.score.toFixed(2), fmt(bestEval.res));

const stages = [
  {iters: 180, sigma: 0.06, steps: 2500},
  {iters: 160, sigma: 0.03, steps: 3500},
  {iters: 120, sigma: 0.015, steps: 6000},
];

for (const st of stages) {
  bestEval = evaluate(best, st.steps);
  for (let iter = 0; iter < st.iters; iter++) {
    const cand = best.slice();
    // Perturb either a subset (4-6 params) or all params for fast local refinement
    const all = iter % 3 === 0;
    for (let i = 0; i < cand.length; i++) {
      if (!all && rand() > 0.35) continue;
      const scale = i === 0 ? st.sigma * 1.2 : i >= 14 ? st.sigma * 2.5 : st.sigma;
      cand[i] += randn() * scale;
    }
    cand[0] = Math.max(0.28, Math.min(0.80, cand[0]));
    const ev = evaluate(cand, st.steps);
    if (ev.score > bestEval.score) {
      best = cand;
      bestEval = ev;
      console.log(`[steps=${st.steps} iter=${iter}] score=${bestEval.score.toFixed(2)}`, fmt(bestEval.res));
    }
  }
}

const full = evaluate(best, 6000);
console.log('\nFINAL 12s CHECK:', fmt(full.res));
const [fwd, left, right, back] = full.res;
const passed = full.res.every(r => r.ok && r.dist > 0.1)
  && Math.abs(left.heading - fwd.heading) > 0.1
  && Math.abs(right.heading - fwd.heading) > 0.1
  && Math.abs(left.heading - right.heading) > 0.1
  && back.x < 0;

if (passed) {
  gaits[0].params = best;
  gaits[0].source_controller = 'radio_02_tuned';
  await writeFile(new URL('dist/assets/gaits.json', root), JSON.stringify(gaits, null, 2) + '\n');
  console.log('SUCCESS! Saved verified 12s walking gait to dist/assets/gaits.json');
} else {
  console.log('Not all 4 checks passed yet — paste output above and I will refine bounds.');
}
sim.dispose();
