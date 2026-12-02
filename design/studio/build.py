"""Build the Radio edition trim kit. Dimensions in mm; source assembly coordinates.
Concept fit prototypes: mechanical integrity checks are not a physical fit validation.
Requires CadQuery 2.6+. No joint or foot geometry is changed.
"""
from pathlib import Path
import json
import cadquery as cq

ROOT = Path(__file__).resolve().parents[2]
OUT = Path(__file__).resolve().parent
DENSITY = 0.00124  # g/mm³ solid PLA estimate
parts = {}
for folder in [OUT/'assembled',OUT/'print',ROOT/'dist/assets/studio']:
    folder.mkdir(parents=True, exist_ok=True)
# Rounded replacement lid, same footprint and 4 x 2.2 mm through holes as v1.3.
lid = cq.Workplane('XY').box(81,64,3.6).edges('|Z').fillet(8).edges('>Z').fillet(1.4)
lid = lid.translate((-3.5,0,171.0))
for x,y in [(-35.5,-24),(-35.5,24),(28.5,-27),(28.5,27)]:
    lid = lid.cut(cq.Workplane('XY').circle(1.1).extrude(10).translate((x,y,166)))
# Small locator for an optional decorative orange dial. It is not an encoder.
lid = lid.union(cq.Workplane('XY').circle(6.8).extrude(1.6).translate((-12,0,172.8)))
parts['01_radio_lid'] = lid.val()
# A recessed, wide frame around the original 27 x 14 mm OLED opening.
visor = cq.Workplane('YZ').box(46,28,1.4).edges('|X').fillet(5)
visor = visor.translate((37.9,0,149.7))
window = cq.Workplane('YZ').box(27.8,14.8,5).translate((37.9,0,149.7))
visor = visor.cut(window)
parts['02_visor_bezel'] = visor.val()
# Two identical side trim pieces; surface ribs do not drill into the electronics tub.
grille = cq.Workplane('XZ').box(54,24,0.7).edges('|Y').fillet(2)
for z in [-9,-6,-3,0,3,6,9]:
    rib = cq.Workplane('XZ').box(50,1.4,1.0).edges('|Y').fillet(.65).translate((0,-.75,z))
    grille = grille.union(rib)
grille = grille.translate((-4,-32.7,150))
parts['03_side_grille'] = grille.val()
# Light hollow dial cap, slip fit with 0.3 mm diametral allowance (unverified).
knob = cq.Workplane('XY').circle(9).extrude(5).edges('>Z').fillet(.7)
knob = knob.cut(cq.Workplane('XY').circle(6.95).extrude(3.6))
# Inset pointer detail in the cap top.
knob = knob.cut(cq.Workplane('XY').box(4,0.9,0.8).translate((5,0,4.8)))
knob = knob.translate((-12,0,172.8))
parts['04_dial_cap'] = knob.val()

report=[]
for name,shape in parts.items():
    assert shape.isValid() and len(shape.Solids())==1, name
    cq.exporters.export(shape, str(OUT/'assembled'/f'{name}.step'))
    cq.exporters.export(shape, str(ROOT/'dist/assets/studio'/f'{name}.stl'),tolerance=.03,angularTolerance=.12)
    # Put a flat backing on the plate; export print STLs in mm at Z=0.
    flat=shape
    if 'visor' in name: flat=flat.rotate((0,0,0),(0,1,0),90)
    if 'grille' in name: flat=flat.rotate((0,0,0),(1,0,0),-90)
    if 'dial' in name: flat=flat.rotate((0,0,0),(1,0,0),180)  # closed top on plate
    b=flat.BoundingBox()
    flat=flat.translate((-(b.xmin+b.xmax)/2,-(b.ymin+b.ymax)/2,-b.zmin))
    cq.exporters.export(flat,str(OUT/'print'/f'{name}.stl'),tolerance=.03,angularTolerance=.12)
    b=shape.BoundingBox()
    report.append(dict(part=name,quantity=2 if 'grille' in name else 1,volume_mm3=round(shape.Volume(),2),solid_PLA_g=round(shape.Volume()*DENSITY,2),bounds_mm=[round(v,3) for v in [b.xmin,b.xmax,b.ymin,b.ymax,b.zmin,b.zmax]],valid=shape.isValid()))
old=cq.importers.importStep(str(ROOT/'cad/v1.3/step/02_trunk_lid.step')).val()
net=sum(p['solid_PLA_g']*p['quantity'] for p in report)-old.Volume()*DENSITY
result={'status':'unprinted fit prototypes','upstream':'thinking0things/duckbert @ 4d0f5d3d4b6340f495b426d909cc4c2824ffc520','parts':report,'net_added_solid_PLA_g_estimate':round(net,2),'note':'Excludes tape and finish. Simulation keeps original mass, collision geometry and flat feet. No claim of fit or stability validation.'}
(OUT/'geometry-check.json').write_text(json.dumps(result,indent=2)+'\n')
(ROOT/'dist/assets/studio/parts.json').write_text(json.dumps(result,indent=2)+'\n')
print(json.dumps(result,indent=2))
