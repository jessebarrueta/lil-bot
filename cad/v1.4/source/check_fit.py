"""Numerical fit checks. These are rigid-body checks, not a flexure simulation."""
from pathlib import Path
import cadquery as cq
from drawer import (TEST, FULL, FLOOR, PIVOT_Y, TOOTH, LEFT, BOLT, HIP, HEIGHT,
                    ORIGIN, box, profile, print_parts, cylinder, gauge)
import sys, tempfile, zipfile, math
from OCP.BRepTools import BRepTools
from OCP.TopoDS import TopoDS_Shape
from OCP.BRep import BRep_Builder

def overlap(a,b):
    return a.intersect(b).Volume()

def quick(sz):
    frame0,tray0=print_parts(sz)
    tray0=tray0.translate((0,0,FLOOR))
    r=sz.right
    # The rail throat is uniform along travel. Its extension over the entire
    # drawer is stricter than the mouth bevel, local wire tunnel or detent.
    throat=profile([(7.6,2.4),(r+1.6,2.4),(r+1.6,3.8),(r,5.4),
                       (r,13.2),(LEFT,13.2),(LEFT,5.4),(7.6,3.8)],-1,sz.stop+1)
    # Verify that the only hard interference on the full path is the tooth.
    assert overlap(frame0,throat.intersect(box(-1,90,-1,sz.stop,2.4,13.2)))<1e-6
    toothbox=box(7,9.6,4.39,8.61,FLOOR,11.)
    rigid=tray0.cut(toothbox)
    assert rigid.cut(throat).Volume()<1e-5
    assert overlap(frame0,tray0)<1e-5
    for side_clearance in (-.39,.39):
        assert rigid.translate((side_clearance,0,0)).cut(throat).Volume()<1e-5
    assert rigid.translate((0,0,.59)).cut(throat).Volume()<1e-5
    assert rigid.translate((0,0,.61)).cut(throat).Volume()>.001
    assert overlap(frame0,tray0.translate((0,-.49,0)))<1e-5
    assert overlap(frame0,tray0.translate((0,-.51,0)))>.001
    assert overlap(frame0,tray0.translate((0,.05,0)))>.001
    # Bound the movement of the pad and tooth using a cantilever deflection
    # curve with the load near y=2.2. No assumption about polymer fatigue.
    L=PIVOT_Y-2.2
    def dx(y,travel):
        u=(PIVOT_Y-y)/L
        return travel*u*u*(3-u)/2.
    d=2.0
    dx_min=dx(5.4,d)
    assert TOOTH+dx_min>LEFT and TOOTH+dx_min-.39>LEFT
    # Verify a shifted hook fits, and the gap behind the pad can take its rotation.
    assert (tray0.intersect(toothbox).translate((dx_min,0,0))).cut(throat).Volume()<1e-5
    assert 3.65+7.6*math.sin(1.5*d/L)<5.8 and 18+d<20.4
    print(sz.name,'| centered & +/-0.39 side slide pass, hard stop and catch pass')
    print('  Side allowance 0.40 per side. Lift 0.60. Take-up 0.50. Nominal engagement 1.20.')
    print('  At 2 mm pad travel, estimated tooth movement %.2f mm (beam approximation).'%dx_min)
    if sz.coupon: return
    # Check free volume for a rectangular gauge. No assessment of battery safety.
    dummy=box(16.6,68.6,8.0,50.0,4,12)
    assert gauge().translate((16.6,8.,4.)).cut(dummy).Volume()<1.e-5
    assert overlap(dummy,tray0)<1.e-5 and overlap(dummy,frame0)<1.e-5
    print('  52 x 42 x 8 mm unpowered gauge volume clears. No connector or wiring assigned.')
    for p in BOLT+HIP:
        assert overlap(cylinder(*p,1.095,-.1,14),frame0)<1e-6
    print('  All 8 fastener paths are open.')

def brep(path):
    s=TopoDS_Shape()
    BRepTools.Read_s(s,str(path),BRep_Builder())
    return cq.Shape.cast(s)

def verify_v13(fc):
    # Source: cad/v1.3/Duckbert_v1_3.FCStd in jessebarrueta/lil-bot
    with tempfile.TemporaryDirectory() as work,zipfile.ZipFile(fc) as z:
        refs={}
        for name in z.namelist():
            if name.endswith('.Shape.brp') and '/' not in name:
                p=Path(work)/name
                p.write_bytes(z.read(name))
                refs[name.split('.')[0]]=brep(p)
    old=refs['_5_lipo_cassette'].translate(tuple(-x for x in ORIGIN))
    f,t=print_parts(FULL)
    t=t.translate((0,0,FLOOR))
    # Compare the bearing floor, countersinks and each bolt column to v1.3.
    def same_region(b):
        a1=f.intersect(b);a0=old.intersect(b)
        assert a1.cut(a0).Volume()+a0.cut(a1).Volume()<1e-4
    same_region(box(-1,82,-1,65,-1,2.4))
    for x,y in BOLT:
        same_region(cylinder(x,y,2.7,0,HEIGHT))
    same_region(box(-.1,7.6,26,38,2.4,13.2))
    print('v1.3 | original floor and hip countersinks, bolt columns and rear cable pass-through match.')
    # Exterior swept volume of the moving part at every position, including extraction.
    sweep=box(8,73,-64,59.9,2.4,12.6).translate(ORIGIN)
    n=0
    exclusions=['_0_fit_coupon','_5_lipo_cassette','battery_lipo_65x55x10']
    for name,obj in refs.items():
        if name in exclusions:continue
        for part in (sweep,f.translate(ORIGIN)):
            vol=overlap(part,obj)
            assert vol<1e-5,(name,vol)
        n+=1
    print('  Neutral assembly | frame and full extraction envelope clear %d other reference solids.'%n)
    print('  Excludes original cell placeholder and cassette, wiring, unmodeled screws and active motion.')

if __name__=='__main__':
    quick(TEST)
    quick(FULL)
    if len(sys.argv)>1: verify_v13(sys.argv[1])
