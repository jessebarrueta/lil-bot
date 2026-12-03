# Validation — Radio / 01

Checked on 2026-12-02. This is a browser and CAD prototype, not a physically validated robot.

## Automated checks

- `npm test`: MuJoCo loads the vendored model; model/provenance hashes match; four 12-second nominal direction scenarios pass the upstream smoke criteria; UI bindings exist.
- `npm run test:renderer`: software renderer uses a depth buffer; a nearer mesh occludes a farther mesh regardless of submission order, and hidden meshes no longer occlude.
- `npm run test:cad`: all four CAD parts are valid solids; print orientations start at Z=0; mounting holes and OLED aperture remain clear.
- `npm run package:trim`: rebuilds the 13-file STEP/STL prototype kit and design notes.

These checks do not prove stability for arbitrary motion sequences, hardware balance, motor torque, print tolerances, or added-trim collisions.

## Browser review

The interactive review covered loading, forward movement, pause, live measurements, original/redesign switching, color and expression changes, mechanism visibility, camera controls and build download links. A 390 px wide embedded viewport was checked for mobile startup, controls and overflow. The review browser has WebGL disabled, so the Canvas2D fallback was visually reviewed. The WebGL/Three.js path has not been visually verified in this environment.

The fallback renders the same model transforms and MuJoCo physics, using simplified lighting. It does not substitute a prerecorded animation.

### Mobile studio follow-up (2026-12-02)

- Reviewed the actual studio in responsive browser frames at 320 × 560, 390 × 700,
  440 × 780, 568 × 320, 844 × 390 and 1280 × 820 CSS pixels. Portrait and landscape
  keep all six driving controls visible with targets at least 44 px high.
- Switched colorways and expressions while scrolling the Design panel. The scene
  and driving dock retained their positions; the selected appearance was visible
  immediately. Forward and Pause also worked with Design selected; Reset restored
  the starting pose.
- Checked the Simulation details dialog, including measurements, notes and close
  behavior. The same controls and metric elements move between compact and desktop
  positions; resizing back to desktop restores the original panel structure.
- Verified that the separate order page still scrolls to its request information,
  shipping FAQ and build-files link. Returning through `?panel=build` opens Build
  while retaining the mobile driving dock. Studio viewport rules are scoped to
  the studio page so they cannot lock the order page.
- `npm test`, `npm run test:renderer`, JavaScript syntax checks and
  `git diff --check` passed. Physics/model assets were not changed.

These are responsive layout checks in the available browser using the Canvas2D
fallback. Actual iPhone Safari, its moving browser bars and device safe areas were
not available for direct testing; the layout uses dynamic viewport units and
safe-area insets to account for them.

## Physical limitations

The browser uses upstream v1.2 flat feet. The physical v1.3 files use R80 curved shoes. New trim meshes are visual attachments; their mass and collisions are not included in physics. The estimated 13.46 g net solid-PLA addition, screw lengths, mounting adhesion and fit all require physical checks. Start with the bezel before printing the full kit.
