# Lil-Bot · Radio / 02 · v1.4 B

**Print the fit tests first.** This bench prototype uses the 68 × 66 mm Radio / 02 shell, both full-side grilles and a side-loading drawer. Revision B replaces the earlier 81 × 64 mm Radio / 01 experiment. The two-piece test from revision A will not mate with the new gauges. The production build is still on hold.

[Illustrated parts checklist](Lil-Bot-Checklist.pdf) · [Fit tests and power log](Lil-Bot-v1.4-Guide.pdf)

![Raised shell with the two inert battery and wire gauges in the open drawer](raised.jpg)

The teal block represents a slim pack. The orange loop reserves space for wiring. The 10 mm spacer lifts the shell and electronics while leaving both grilles, the hips, rails and latch unchanged. The front stays open for inspection.

## Choose one drawer plate

| What you have | File | Pieces |
|---|---|---|
| Starting from scratch | [Both heights](reserve/R02-Power-Bay.3mf) | 7, including everything below |
| Already have the three revision B parts | [Add the taller bay](reserve/R02-Bay-Add-On.3mf) | 4, a spacer and three gauges |
| Checking only the compact version | [Original-height test](print/Lil-Bot-v1.4-Fit-Test.3mf) | 3, the tub section, bridge and full drawer |

Select the A1 Mini and 0.4 mm nozzle in Bambu Studio. Use plain PLA, 100% scale, 0.20 mm layers, three walls, 20% infill, no supports and no raft for the test plates. Import as individual objects. The geometry files have no embedded printer settings. Check the layer preview for the spring gap and flat contact with the plate.

1. Put the tub section flat, opening toward you. Flip the short bridge over from its print orientation. Hold the rounded edge toward you with its two holes aligned to the front holes in the tub. The fixture fills one cut groove so the bridge can print flat. Both sides of the actual shell keep all nine grooves.
2. Start empty. Lead with the plain end. Keep the ribbed pad on the left. Let it latch, then give the grip a light tug. Expect about 0.5 mm of play. To remove, slide the pad about 2 mm right toward the grip and pull the grip. Stop if it binds or turns white. Check for a flared first layer and stray strands. Try five gentle cycles.
3. Lift off the bridge. Place the open side of the U-shaped spacer toward you. Line up the four corner holes and replace the bridge on the front pair. Hold the stack together by hand. The spacer extends past the edges of the cropped test base.
4. Put the one-bar block on the left and the narrow open loop on the right, both lengthwise. Check slide and release. Remove both, then center the two-bar block by itself and repeat. Never force the parts. Use only the plastic blocks.

| Inert geometry, width × length × height | Purpose | Nominal clearance under the entry |
|---|---|---|
| [30 × 44 × 7 mm](print/Test-Gauge.stl) | Optional original-height reference | 0.8 mm, no spacer |
| [17 × 45 × 12 mm](reserve/Bay-Slim.stl) | [Published slim 2S dimensions](https://betafpv.com/products/300mah-2s-lipo-battery-2pcs) | 5.8 mm with spacer |
| [10 × 40 × 14 mm](reserve/Bay-Leads.stl) | Rough cable space beside the slim block | 3.8 mm with spacer |
| [27 × 45 × 16 mm](reserve/Bay-Wide.stl) | Larger design allowance, tested alone | 1.8 mm with spacer |

The slim layout gives us more room for wiring. The wide layout still needs a cable route. Neither is a finished battery carrier. Check pack tolerances, plug and balance connector, cable bends, disconnection before extraction, strain relief, retention without pressure on a pouch, insulation, ventilation and separation from fasteners. The raised version needs a finished closure, revised fastener lengths and a gait check with the added height and mass. Keep batteries out of these fixtures.

## Power plan

[Duckbert's firmware](https://github.com/thinking0things/duckbert/blob/4d0f5d3d4b6340f495b426d909cc4c2824ffc520/firmware/duckbert_walk/duckbert_walk.ino#L22-L27) warns that six stalled SG90s can demand several amps. The [Lil-Bot sketch](https://github.com/jessebarrueta/lil-bot/blob/4cc4908933209cf8965cbe1d41b400e90d966142/firmware/duckbert_walk/duckbert_walk.ino#L157-L169) starts limp. Wake-up staggers the six joints by 400 ms and ramps each pulse train for 1.2 s. This helps at startup. It cannot guarantee a ceiling on current while the robot walks or braces itself.

- Bench-test with the controller on USB and a dedicated current-limited 5.0 V motor supply. With all power disconnected, check for a link between the shield's servo V+ and the board or USB positive. If tied or uncertain, bypass that power path with a separate rated distribution block. Connect the grounds at the motor supply return and keep high-current returns out of the controller. Verify voltage and polarity before connecting. Keep current limits within the ratings of the entire path.
- Use the last page of the guide. Test one unloaded servo, then two, then all six. Power off between wiring changes. Only test supported motion after checking the mechanics and calibration. Stop for binding, heating, supply limiting or resets. Do not intentionally stall the servos.
- Compare voltage at the source and the furthest servo. Capture short dips and current peaks with suitable fast instrumentation. The supply display may miss them. Send `?` over USB serial at 115200 after a restart. `rst=BROWNOUT` indicates a controller undervoltage reset. An independently powered controller can keep running during a motor supply dip. A reboot marked `POWERON` can also follow a full power interruption.
- Plan for a high-discharge 2S pack feeding a regulated 5 V servo branch and a separately regulated logic branch. A hypothetical 5 V × 6 A servo peak draws 4.5 A from 7.4 V or 9.0 A from 3.7 V at 90% efficiency, before logic. Demand rises as loaded input voltage falls. These are examples. Measure sustained load, peaks and duration before choosing a converter or pack. Check output headroom at the lowest loaded input voltage, available cooling and actual lead loss.
- A battery build needs suitably rated connectors, switch, wiring, overcurrent protection, per-cell low-voltage protection and a matching external balance charger. Keep raw 2S voltage away from the servos and controller. Follow the pack maker's limits. No battery, charger or regulator is approved by this fit study.

[Servo supply guidance](https://learn.adafruit.com/16-channel-pwm-servo-driver/hooking-it-up) · [Transient current measurement](https://www.keysight.com/zz/en/use-cases/measure-dc-inrush-current.html) · [Regulator limits](https://www.pololu.com/product/4091) · [Lithium battery guidance](https://www.horizonhobby.com/on/demandware.static/-/Sites-horizon-master/default/Manuals/31459.2-HHD_Battery_Manual_LiPo_CE.pdf)

## Other interfaces

- [SG90 case test](print/R02-SG90-Gauge.3mf) checks a proposed 23.5 × 13.1 mm hole. Lead with the wire and make sure the ears lie flat. It cannot establish screw or spline alignment.
- [Ankle fit](print/R02-Ankle-Fit.3mf) checks the rigid shin key and its two pilots against the rocker pocket. Turn the key over from its print orientation and press straight in. Look for a flush shoulder and aligned holes. The sliding shoe and wedge from the earlier robot are retired.
- Compare the display holes to page 4 of the checklist, printed at actual size. The shell measures 23.5 × 23.0 mm between centers. Check the board, connector and visible pixels before selecting a display or adapter.

## Assembly review and source

![Original-height Radio / 02 with drawer closed](closed.jpg)

[Original-height assembly](review/R02-Assembly-View.3mf) · [Raised assembly with gauges](review/R02-Tall-Assembly-View.3mf) · [Compact drawer open](preview.jpg)

Both assembly views use assembled coordinates. **Do not slice the assembly views.** The [shell, tub and drawer plate](print/Lil-Bot-v1.4-Side-Drawer.3mf) is for review. Check supports and orientations separately before printing any complete body or leg. The 19-part inventory covers the compact robot. The spacer adds a twentieth part to the height study.

These models derive from the [Radio / 02 visual assets](https://github.com/jessebarrueta/lil-bot/tree/4cc4908933209cf8965cbe1d41b400e90d966142/dist/assets) used by Lil-Bot's renderer, building on [Duckbert](https://github.com/thinking0things/duckbert). All 20 meshes were checked against the recorded SHA-256 values and separated into 36 closed solids. The generator modifies the lower tub and shell for the drawer, clears the visor and electronics deck, seats the cheek, adds servo boss relief and joins each shin and ankle with a new key into the rocker. The render depicts simulated hardware. Physical servo mounting, horn seats, threaded joints, clearances during walking and wiring remain open.

The [CSG edits](source/parts.scad), [parametric drawer](source/drawer.py) and [spacer and gauges](source/reserve.py) are editable. STEP files cover the new parametric parts. The full assembly is mesh-derived. No native SolidCraft source was changed.

To reproduce in this repository, use Python 3.12 and OpenSCAD 2021.01 on the command path. Run from this folder in a virtual environment with Python assertions enabled.

```sh
python -m pip install -r source/requirements.txt
python source/build.py
python source/reserve.py
```

The standalone ZIP includes a separate input directory for rebuilding. Within that ZIP use `python source/build.py input` for the second command. The meshes in that folder are unmodified simulator inputs. Keep them out of the slicer.

[Part manifest](checks/manifest.json) · [Base tests](checks/Verification.txt) · [Spacer tests](checks/BayTest.txt) · [Gauge measurements](checks/BayGauge.json)

The checks cover orientation, closed contours, 3MF readback, neutral pose and released travel. The tall option also checks the solid bounding boxes of the gauges against the opening for the whole slide and verifies obstruction without the spacer. The allowed volume threshold for intersections is 0.001 mm³. Nothing here establishes real print tolerance, latch fatigue, electrical safety or walking performance.
