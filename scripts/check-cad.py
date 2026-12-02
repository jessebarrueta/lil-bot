from pathlib import Path
import json,struct
import cadquery as cq
root=Path(__file__).resolve().parents[1]
folder=root/'design/studio'
report=json.loads((folder/'geometry-check.json').read_text())
for part in report['parts']:
 name=part['part'];s=cq.importers.importStep(str(folder/'assembled'/f'{name}.step')).val()
 assert s.isValid() and len(s.Solids())==1,name
 assert abs(s.Volume()-part['volume_mm3'])<.1,name+' volume changed'
 data=(folder/'print'/f'{name}.stl').read_bytes();n=struct.unpack_from('<I',data,80)[0]
 assert len(data)==84+n*50
 zs=[struct.unpack_from('<f',data,84+i*50+12+j*12+8)[0] for i in range(n) for j in range(3)]
 assert abs(min(zs))<.02,(name,min(zs))
lid=cq.importers.importStep(str(folder/'assembled/01_radio_lid.step')).val()
for x,y in [(-35.5,-24),(-35.5,24),(28.5,-27),(28.5,27)]:
 probe=cq.Workplane('XY').circle(1.09).extrude(8).translate((x,y,167)).val()
 assert lid.intersect(probe).Volume()<1e-6,'Lid screw hole obstructed'
visor=cq.importers.importStep(str(folder/'assembled/02_visor_bezel.step')).val()
window=cq.Workplane('YZ').box(27,14,5).translate((37.9,0,149.7)).val()
assert visor.intersect(window).Volume()<1e-6,'OLED active area obstructed'
print('PASS: 4 valid STEP solids; 4 print STLs at Z=0; original lid screw locations clear; OLED aperture clear.')
