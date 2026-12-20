# Lil-Bot Radio 01 · v1.4 A

A side-loading battery drawer under the grille. The fixed frame replaces the v1.3 cassette, and the tray slides out without removing the rear panel. This is a **mechanical prototype for unpowered tests**. It has passed the CAD and file checks below and still needs a physical print.

[Small fit test](print/Lil-Bot-v1.4-Fit-Test.3mf) · [Illustrated bench guide](Lil-Bot-v1.4-Guide.pdf) · [Full print](print/Lil-Bot-v1.4-Side-Drawer.3mf) · [Full assembly STEP](step/Full-Assembly.step)

<img src="preview.jpg" width="560" alt="Radio 01 body with the orange tray extending from below the side grille and the face to the right">

*CAD illustration. The body and display show orientation. The full plate contains the frame and drawer only.*

## Print the small pair first

Start with **Lil-Bot-v1.4-Fit-Test.3mf**. The small frame and drawer share the full design’s rail profiles, spring length, catch, grip section and running clearances. The width and depth are reduced. This checks feel and release before investing in a full frame. It cannot check full-length warping or body fit.

- Bambu A1 Mini starting profile with a 0.4 mm nozzle, plain PLA, 0.20 mm layers, 3 walls, 20% infill, 100% scale. Leave supports and raft off. A single color is fine.
- The 3MF files contain geometry only. Use your printer profile, keep both separate objects flat as supplied, preview the slice, then print. No screws, power or battery are needed for the small pair.
- If the slicer asks about importing individual STLs, load as separate objects. The alternate pair is [Test-Frame.stl](print/Test-Frame.stl) and [Test-Drawer.stl](print/Test-Drawer.stl). All sizes are in millimetres.

### Five cycles by hand

1. Let both parts cool. Clear loose strands from the spring slot. Hold the frame flat with the open end facing you. Keep the drawer open side up with its ribbed tab on your left.
2. Start the plain end under both rails. Slide straight in. If the tooth resists at the very end, ease the tab right and release it once seated. Stop if the rails bind.
3. Look for a flush front and a spring that returns on its own. Tug lightly on the recessed grip. Expect about 0.5 mm of travel before the catch holds.
4. Slide the ribbed pad to the right about 2 mm, toward the grip. Hold the pad there and pull on the grip. Avoid pulling on the spring.
5. Repeat five times. Pass if it slides smoothly, holds each tug, releases without prying and springs back cleanly. Stop if the spring whitens, cracks or takes a permanent bend.

| Observation | What to check |
| --- | --- |
| Sticks from the first few millimetres | Check the leading corners and first layer for a flared edge. Keep the original scale. |
| Binds midway | Check flatness, loose strands in the guides and which rail rubs. |
| Closes but pulls straight out | Check whether the tooth returns into the pocket on the left. |
| Needs a tool to release | Stop. Inspect the spring slot and the gap next to the pad. |
| Small test passes but the installed version binds | Compare the full tray on the bench and in the robot. Check screw heads, wire routing and frame distortion. |

Before modifying the parts, record the point of first resistance, whether the latch holds and releases, the filament and any visible wear. A top view and an end view help distinguish rail drag from a tight latch.

## Full-size bench build

1. After the small pair passes, print **Lil-Bot-v1.4-Side-Drawer.3mf** with the same settings. Repeat the five cycles on the bench. Alternate meshes are [Full-Frame.stl](print/Full-Frame.stl) and [Full-Drawer.stl](print/Full-Drawer.stl).
2. Optionally print [Optional-Gauge.stl](print/Optional-Gauge.stl) separately. Place this hollow **52 × 42 × 8 mm** rectangle in the main pocket with its long side parallel to the grip. Use the center bar to lift it out. It checks size only. It does not simulate mass, cell swelling, leads or a connector.
3. Keep power disconnected. Replace v1.3 part 15 (`print/body/15_battery_cassette.stl`) with the empty frame. With the opening facing you, the display faces right. The four body fastener holes, four hip fastener holes and rear cable passage follow the original part. Check that hip screw heads sit flush with or below the running floor.
4. Keep cables outside the entire slide path. Check the empty tray again in the installed frame. Verify access and leg clearance with the robot stationary before any motion tests.

**Leave real cells out.** The v1.3 65 × 55 × 10 mm placeholder exceeds the new pocket. Before choosing a pack, measure servo current on the bench, check balance and reserve room for the actual protected pack, insulation, leads, connector and strain relief. Electrical contacts, power conversion, protection and charging are outside this prototype.

## Dimensions and validation

| Feature | Nominal size in mm |
| --- | --- |
| Small plate bounds | 72.6 × 46.3 × 13.2 |
| Full plate bounds | 81 × 136.95 × 13.2 |
| Installed frame | 81 × 64 × 13.2, same height as v1.3 |
| Full drawer | 65 × 59.9 × 10.2 |
| Main rectangular space to underside of body | 54.4 × 43.2 × 9.2 |
| Inboard trough reserved for routing | 6.1 wide, with a crossover notch |
| Guides | 45° capture, 0.40 per side, 0.60 lift when centered |
| Spring | 1.6 thick in the print plane, 1.2 tooth engagement, 0.5 take-up |
| Local origin in original assembly | (−44, −32, 117), drawer extracts along −Y |

[Verification log](checks/Verification.txt) covers manifold, oriented meshes, strict 3MF readback, bed layout, closed 0.20 mm cross-sections, solid STEP readback, the two travel stops and the empty extraction path in the neutral assembly. The installed model was checked against 38 surrounding solids including trim and shoes. The release estimate uses an ideal cantilever. No physical testing, fatigue simulation or toolpath validation has been performed. Fastener heads, leads, active leg movement and gait balance need separate checks.

## Editing and rebuilding

The working dimensions live in [source/drawer.py](source/drawer.py). The [STEP directory](step/) has separate solids and two-body assemblies. Full-size STEP files use the v1.3 placement. The small test has a local origin. Use the flat meshes for printing. Existing CAD, SolidCraft and print assets remain unchanged.

Run the following with Python 3.12 inside this directory in a virtual environment.

```sh
python -m pip install -r source/requirements.txt
python source/build.py
python source/layers.py
python source/check_fit.py
```

From this directory in a Lil-Bot checkout, run two additional checks and generate the optional installed reference. An extracted package can use the corresponding absolute paths to the FreeCAD file and repository root.

```sh
python source/check_fit.py ../v1.3/Duckbert_v1_3.FCStd
python source/reference.py ../..
```

The second command creates `reference/Lil-Bot-v1.4-Installed.step` with 40 solids. The downloadable package includes this file. It omits the old battery placeholder, small hardware, shoe keys and wiring. Use it for placement and clearance review.

## Origin

Based on [Lil-Bot Radio 01](https://github.com/jessebarrueta/lil-bot/tree/4cc4908933209cf8965cbe1d41b400e90d966142) and [Duckbert by thinking0things](https://github.com/thinking0things/duckbert/tree/4d0f5d3d4b6340f495b426d909cc4c2824ffc520). See the original [provenance](https://github.com/jessebarrueta/lil-bot/blob/4cc4908933209cf8965cbe1d41b400e90d966142/dist/assets/provenance.json) and [upstream notes](https://github.com/jessebarrueta/lil-bot/blob/4cc4908933209cf8965cbe1d41b400e90d966142/docs/UPSTREAM-README.md). This revision does not relicense upstream files.
