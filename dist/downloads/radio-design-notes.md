# Lil Bot — Radio / 01 trim prototypes

A warm cream and charcoal version of Duckbert, with instrument-like ribbed sides,
a small orange dial cap and the original OLED eyes. Inspired by Jesse's QUAD amp
color scheme and his supplied retro speaker reference.

**Status: unprinted fit prototypes.** CAD solid validity is checked. Physical fit,
screw length, tolerances, attachment strength and gait stability are not yet tested.

## Included parts

| Part | Quantity | Intended finish | Attachment |
| --- | ---: | --- | --- |
| `01_radio_lid` | 1 | Cream PLA | Original four lid screw positions; check screw length with thicker lid |
| `02_visor_bezel` | 1 | Charcoal PLA | Temporary thin removable tape around the outside of the OLED window |
| `03_side_grille` | 2 | Cream PLA | Temporary thin removable tape on side walls; identical pieces, mirror placement |
| `04_dial_cap` | 1 | Orange PLA | Slip over the lid locator; friction fit is untested |

The dial is decorative. No encoder, switch, speaker, microphone or camera has been
added to the hardware. The two small colored tabs shown in the browser are optional
appearance accents, not CAD parts or functional controls. The generated concept
image explores the look; the STEP and STL files are authoritative for actual geometry.

## What stays the same

- Original v1.3 trunk tub, battery cassette, all joint locations and six-servo layout.
- Original electronics, OLED mounting, firmware and calibration procedure.
- The physical robot's original R80 rocker shoes. The new trim kit contains no feet.
- Stock lid footprint: 81 × 64 mm, corner radius 8 mm.
- Lid hole centers: `(-35.5, -24)`, `(-35.5, 24)`, `(28.5, -27)`, `(28.5, 27)` mm in the upstream assembly frame; holes are 2.2 mm diameter.

## Changed geometry

- Lid thickness increases from 2.4 to 3.6 mm, with a 1.4 mm top edge radius and a small cap locator.
- Visor: 46 × 28 × 1.4 mm; a 27.8 × 14.8 mm open window surrounds the original 27 × 14 mm active OLED. The backing sits 0.2 mm forward of the nominal front face before mounting tape; tape thickness and viewing angle need checking.
- Side grilles: 54 × 24 mm, approximately 1.6 mm maximum depth. Surface ribs only; no holes cut into the electronics enclosure.
- Dial cap: 18 mm diameter, 5 mm high; 13.9 mm bore over a 13.6 mm locator. This 0.3 mm diametral allowance is a starting point, not a verified fit.

The geometry report estimates **13.46 g net added solid PLA**, after subtracting the
original lid. That excludes tape and finish. Slicer mass will differ. Keeping the
same joint layout does not prove the new mass is compatible with the existing gait.

## First print and fit sequence

1. Print the upstream servo-fit and rocker-shoe coupons when building the robot from scratch.
2. Print one visor bezel. Check that the OLED is unobstructed, including from off-axis views; do not drill the face or change the original M2×4 OLED mounting screws.
3. Print the lid and cap. Confirm the four holes, boss fit, screw engagement and clearance to boards and wires. Do not force a cap that is too tight.
4. Fit the side trim with removable tape. Keep the rear ports, top screw access, seams and wire exits clear. The grille is decorative and must not be relied on for ventilation.
5. Move each joint through its real range with the robot supported and motor power off. Secure cable slack away from the legs.
6. Weigh the robot and trim. Recalibrate and test short, supported gait trials before free walking. Check servo current and temperature under the changed load.

Suggested first-pass print settings: PLA, 0.2 mm layers, three walls. These are
starting settings for the prototypes. Inspect the slicer's layer preview and the
small visor/rib sections. STLs in `print/` have flat backing faces oriented at Z=0.
The hollow cap prints with its closed top on the plate. The assembled STEP files
use the upstream millimeter assembly coordinates.

## Simulator limits

The browser renders these actual STL trim meshes, attached to the original torso.
The trim is **appearance only**: original v1.2 inertias, masses, contact geometry
and the six-servo controller are unchanged. The original flat feet remain in the
simulation. Physical v1.3 uses R80 curved shoes and different walking firmware.
The simulator can demonstrate the original controller, not certify the new trim's
stability. Mechanism view makes the original tub/cassette translucent and hides
trim. Canvas compatibility rendering uses the same MuJoCo transforms when WebGL
is unavailable.

## Regenerate

From the repository root, using Python with the pinned CadQuery dependency:

```sh
python -m pip install -r design/studio/requirements.txt
python design/studio/build.py
python scripts/package-trim.py
```

`geometry-check.json` records validity, bounding boxes, quantities and solid PLA
mass estimates. `assembled/` contains editable STEP exports. Browser STLs are in
`dist/assets/studio/`; print-oriented STLs are in `design/studio/print/`.

Upstream source: [thinking0things/duckbert](https://github.com/thinking0things/duckbert),
commit `4d0f5d3d4b6340f495b426d909cc4c2824ffc520`. Original attribution and third-party
notices remain in the repository.
