import {copyFile,readFile,writeFile,mkdir} from 'node:fs/promises';
import {createHash} from 'node:crypto';
import path from 'node:path';

const root = path.resolve(new URL('..', import.meta.url).pathname);
const srcDir = process.argv[2] || '/private/var/folders/7w/6yj7kdb95k74h31x28pfbs5r0000gn/T/solidcraft-mcp-54922-3ab51d20';
const meshesDir = path.join(root, 'dist/assets/meshes');
await mkdir(meshesDir, {recursive: true});

const files = JSON.parse(await readFile(path.join(root, 'dist/assets/files.json'), 'utf8'));
const mesh_sha256 = {};

for (const rel of files) {
  const name = path.basename(rel);
  const src = path.join(srcDir, name);
  const dst = path.join(meshesDir, name);
  await copyFile(src, dst);
  const bytes = await readFile(dst);
  mesh_sha256[name] = createHash('sha256').update(bytes).digest('hex');
  console.log(`Copied ${name} (${(bytes.length / 1024).toFixed(1)} KB)`);
}

const xmlBytes = await readFile(path.join(root, 'dist/assets/robot.xml'));
const filesBytes = await readFile(path.join(root, 'dist/assets/files.json'));
const provenance = {
  model: 'Lil Bot Radio / 02',
  cad_revision: 'radio_02_solidcraft',
  visual_meshes: 'SolidCraft Radio / 02 per-body binary STLs exported in MuJoCo +X-forward frame (chord 0.15 mm)',
  mesh_sha256,
  manifest_sha256: createHash('sha256').update(filesBytes).digest('hex'),
  model_sha256: createHash('sha256').update(xmlBytes).digest('hex'),
  physics: 'SolidCraft measured PLA volumes (1240 kg/m3) + real Duckbert component masses (6x SG90, ESP32-C3, MPU-6050, 0.96 OLED, LiPo)',
  contact: 'Lateral R80 cradle roll-rocker mesh collision soles (flat front-to-back, R80 left-to-right) centred at y = +/-28 mm',
  colour: 'Native multi-material Radio / 02 meshes supporting Warm signal, Night shift, Sea glass, and Bordeaux palettes',
  controllers: ['v11_walk'],
  controller_source: 'Periodic CPG + IMU roll/pitch PD balance controller',
  steering: 'Hip swing amplitude asymmetry, 10 percent maximum, with slew-limited targets'
};

await writeFile(path.join(root, 'dist/assets/provenance.json'), JSON.stringify(provenance, null, 2) + '\n');
console.log('Updated dist/assets/provenance.json with exact SHA-256 hashes.');
