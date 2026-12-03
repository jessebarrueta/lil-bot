# Lil Bot in SolidCraft

Open `lil-bot.sc` in [SolidCraft](https://solidcraft.io/). It contains the original robot assembly plus the Radio lid, visor, both side grilles, and dial cap, already placed in millimetres. `lil-bot-radio.step` is an interchange copy of the visible assembly.

Created and evaluated with the official SolidCraft CLI 0.54.1 on December 3, 2026. The native file is self-contained; it does not depend on the original files being available at a particular disk path. Open the `.sc` through SolidCraft's file-open control; the website's download is a ZIP containing both formats and these notes.

## What is editable

The parts are imported solid bodies. They can be selected, measured, and used as the starting point for new SolidCraft features. The mirrored right grille is a SolidCraft mirror feature. Body names distinguish the Radio pieces, original mechanism, motors, and electronics envelopes.

The import does **not** recreate the original FreeCAD feature tree. Keep `cad/v1.3/Duckbert_v1_3.FCStd` as the authoritative source for the original assembly and `design/studio/build.py` for the parametric trim. The import also omits source-specific BOM, association, and metadata fields. The exported STEP is geometry, not a substitute for these sources.

## Assembly and visibility

- Original source: `cad/v1.3/Duckbert_v1_3.FCStd`, imported as solids.
- Radio trim: the four STEP files in `design/studio/assembled/`.
- The second side grille is mirrored about XZ.
- The original `02 trunk lid` is hidden because the Radio lid replaces it.
- The importer also produces a body named `Duckbert_v1_3` near the origin (a separate plate-shaped source object). It is retained as a hidden reference, not included in the visible assembly or STEP export.
- There are **38 solid bodies in the native file**, including the two hidden references; the STEP contains **36 bodies**.
- Motor and electronics envelopes are space reservations, not exact purchased-component models. Separate curved shoes from the print files have not been added to this assembly.

## Validation and next edits

SolidCraft evaluated all 38 native bodies as closed with positive volume. The model was rendered and visually checked with both grilles, the replacement lid, visor, and dial in place. This checks the import and assembly presentation; it does not validate print tolerances, fasteners, cable clearance, added mass, or walking performance.

The current dial is a decorative cap on a locator. Choose and measure the rotary encoder before adding a shaft bore, mounting hardware, wire route, and internal clearance. Do not print an assumed encoder mount. Expressions can already be explored through the studio's LOVE-to-EVIL dial; physical monochrome displays can use the brow shapes without relying on red eyes.

For geometry checks with the official CLI:

```sh
uvx solidcraft eval design/solidcraft/lil-bot.sc --json-out /tmp/lil-bot-cad-check.json --quiet
uvx solidcraft snapshot design/solidcraft/lil-bot.sc --out /tmp/lil-bot.png --view iso
```

Original robot work is by [thinking0things/duckbert](https://github.com/thinking0things/duckbert); see the repository's upstream license and attribution.
