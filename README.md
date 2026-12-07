# Lil Bot · Radio / 01

A little robot with the soul of a music machine.

Lil Bot redesigns [Duckbert by thinking0things](https://github.com/thinking0things/duckbert)
with a warm cream shell, charcoal face frame, ribbed side trim and an orange dial cap.
The six-servo mechanism remains the starting point.

<img width="1672" height="941" alt="Ivory Retro Speaker Biped Concept" src="https://github.com/user-attachments/assets/6e87181e-5056-4f8e-99a8-d374d6d77f90" />

*Generated appearance study. The actual trim CAD is simpler and remains unprinted.
It is not a photo of a built or tested robot.*

## Try it

**[Open the live studio](https://enormousbrain.com/lil-bot/)** · [Project feature](https://enormousbrain.com/#Lil-Bot)

The browser studio includes real MuJoCo walking physics, an orbitable 3D model,
original/redesign comparison, four colorways, animated eye expressions, mechanism
view, front/side cameras, grid, live measurements and downloadable trim prototypes.
It also supports Canvas2D rendering when WebGL is disabled, using the same physics.
On phones, the robot preview and driving controls stay visible while the Play,
Design and Build settings scroll independently. Live measurements and model notes
are available from **Play → Simulation details**.

```sh
npm ci
npm run vendor
npm test
npm run serve
```

Open `http://127.0.0.1:8768`. Node.js 22+ and Python 3 are required. The complete
`dist/` folder can also be served over HTTPS. No API keys or backend are needed.
MuJoCo requires cross-origin isolation. The project-scoped service worker supplies
COOP/COEP headers and reloads once where the host does not supply them.

- Tap a direction to keep moving. Hold WASD or arrow keys for keyboard control.
- Space or Pause freezes simulation time. Releasing the direction keys invokes
  the upstream settling controller; it is different from pausing.
- Reset restores the original settled pose and camera.
- Playback speed changes simulation clock speed, not servo/gait tuning.
- Drag to orbit; scroll/pinch to zoom. Camera and design controls do not drive hardware.
- Appearance choices are remembered in this browser.

## Amp Playground

**[Play QUAD](https://enormousbrain.com/lil-bot/amps/playground/)** · [Meet the amp collection](https://enormousbrain.com/lil-bot/amps/)

### Production website source

The existing `lil-bot` Vercel project deploys `main`. Keep the robot studio and
all public Amp/Vocal files together on this branch: `dist/amps/playground/`,
`dist/amps/plugin-alpha/`, `dist/amps/vocals/`, and the QUAD interest form and API.
The main portfolio lives in `jessebarrueta/enormousbrain` and proxies
`/lil-bot/*` to this project.

The published music web files were restored from `feat/vocal-playground-studio`
at `d91b59c`, which includes the Amp alpha.8 downloads and QUAD interest list from
`feat/amp-native-plugin` at `852c555`. Native plug-in development remains on those
feature branches; merge their web changes into `main` before publishing them.

[Download the plug-in alpha](https://enormousbrain.com/lil-bot/amps/plugin-alpha/) ·
[Open Vocal Studio](https://enormousbrain.com/lil-bot/amps/vocals/) ·
[QUAD interest-list configuration](docs/quad-interest.md)

Run `npm run test:amp`, `npm run test:vocals`, and `npm run test:interest` when
changing the music pages or signup handler. The signup API uses the existing
private Blob store; keep its environment configuration and saved signups intact.

QUAD brings the same tactile design to a browser instrument: an interactive 3D amp,
two selectable effect chains, an A/B morph slider, and clean comparison. Play
Jesse’s guitar stem from “Weird & Pretty,” follow its Spotify link, try the
synthesized demo, or open your own audio.

Customize A/B opens a small slide-out editor with independent drive/fuzz, tone
filter, delay, and reverb controls. Knobs and sliders apply edits as you move them;
delay can use a manual time or a tempo division. In Dynamics, adjust the gate and
compressor, then drag the six-stage signal chain or use Earlier/Later to reorder
it. A gate after delay or reverb can deliberately chop the tails. Reordering
rebuilds effect history with a short transition.

Save complete sounds—including both sides’ parameters and signal order—in a
browser-local library, then assign any five to the performance bank. Optional
on-device hand tracking maps one to five fingers to those slots; a closed fist
bypasses effects. Touch and keyboard controls work too. Presets change immediately
by default. The optional “On the next bar” switch in Tone and Camera starts off
each visit and syncs changes to beat one when playback has a known BPM.

The app falls back to an interactive illustration when WebGL2 is unavailable.

For a fresh checkout, `npm run prepare:amp` restores the verified camera WASM
from its compressed source. `npm run serve` and the Vercel build run this step
automatically; it needs only Node's built-in modules.

`npm run test:amp` checks audio timing, synthesis, dynamics, presets, and lifecycle behavior.
[Playground architecture and content notes](docs/amp-studio.md).

## Hand-built edition

[Order a Lil Bot](https://enormousbrain.com/lil-bot/order/): individually numbered,
small first run with final size TBD. Current target is **$175 + $15 U.S. shipping**,
based on a provisional $70 materials budget at 2.5×. The page takes email requests;
paid orders are not open. [Pricing and Stripe/Link setup](docs/ordering.md).

```sh
npm run build:order
npm run test:orders
```

## Hardware and prototype status

| Area | What is included | Status |
| --- | --- | --- |
| Original robot | Upstream v1.3 print files, CAD, firmware and calibration tools | Retained from upstream; not built/tested by this project |
| Radio trim | Replacement lid, visor, two side grilles and hollow dial cap | Valid CAD solids; unprinted fit prototypes |
| Simulated drivetrain | Upstream six-servo v1.2 controller, masses and flat soles | Four 12-second nominal walking checks pass |
| Trim in simulation | Actual new STL meshes follow the torso | Visual only; added mass and collisions not modeled |
| Physical walking | v1.3 R80 curved shoes and firmware | Requires assembly, calibration and testing on hardware |

The trim adds an estimated **13.46 g of solid PLA net of the old lid**. Mass, fits,
clearance and screw length need physical validation. The orange dial is decorative;
no encoder or audio hardware is included. Start with the bezel fit check.

[Trim design and print notes](design/studio/README.md) ·
[Download prototype kit](dist/downloads/radio-trim-prototypes.zip) ·
[Original build guide](https://github.com/thinking0things/duckbert/tree/4d0f5d3d4b6340f495b426d909cc4c2824ffc520#readme)

## Repository map

- `dist/`: browser studio, runtime dependencies and downloadable trim kit.
- `design/studio/`: CadQuery generator, editable STEP, print-oriented STL and geometry report.
- `print/`, `cad/v1.3/`, `firmware/`, `control/`: original Duckbert physical build.
- `scripts/`: vendor, physics checks, CAD checks and kit packaging.
- `docs/`: upstream documentation, project validation notes and appearance concept.
- `vercel.json`: standalone static hosting and cross-origin isolation headers.
- `deployment/enormousbrain/`: portfolio feature and deployment manifest.

## Attribution

Derived from **thinking0things/duckbert**, pinned at
`4d0f5d3d4b6340f495b426d909cc4c2824ffc520`. The original README is preserved in
`docs/UPSTREAM-README.md`; original model provenance is in
`dist/assets/provenance.json`. The upstream source snapshot does not contain a
project-level license. This project does not relicense those files.

MuJoCo 3.6.0: Apache-2.0; Three.js 0.178.0: MIT. Their license files remain under
`dist/vendor/`. The new design work is for Jesse's Lil Bot project and does not imply
an affiliation with the speaker manufacturer or upstream project author.
