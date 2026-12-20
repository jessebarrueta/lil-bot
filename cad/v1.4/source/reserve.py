"""Removable height study for Radio / 02 v1.4 B. Run after build.py.
Four extra pieces fit on top of the existing three-piece dry-fit fixture.
No cells, connectors, strain relief, or electrical protection are modeled.
"""
import hashlib, json
from pathlib import Path
from build import ROOT, WORK, P, flat, bed, layers, check, make3mf, write, read, vol
from derive import STEP
from drawer import rounded_plate, box, cylinder, one, cq
from collisions import checkset
from meshdata import np
H = 10.0  # mm added between tub and shell. The demo uses H=10.
LABEL = 'R02-Power-Bay'
LOC = ROOT/'reserve'
TEST = WORK/'space'

def cq_ar(name,shape):
    path=STEP/(name+'.step')
    cq.exporters.export(shape,str(path))
    solid=cq.importers.importStep(str(path)).val()
    assert solid.isValid() and abs(shape.Volume()-solid.Volume())<.003
    points,faces=shape.tessellate(.002,.035)
    ar=np.array([q.toTuple() for q in points]).round(6)[np.array(faces)]
    assert abs(vol(ar)-solid.Volume())<1,(name,vol(ar),solid.Volume())
    return ar

def collar(h):
    """U-shaped spacer touching the four screw lands of the original tub."""
    outer = rounded_plate(-34,34,-33,33,0,h,8)
    inner = rounded_plate(-31.6,31.6,-30.6,30.6,-1,h+1,5.6)
    s = outer.cut(inner, box(-21.4,21.4,-40,-29,-1,h+1))
    for i in (-1,1):
        for j in (-1,1):
            x, y = 26*i, 25*j
            # Contact pads tie the pilot holes to both adjacent walls.
            px, py = sorted((x,31.9*i)), sorted((y,31.0*j))
            s=s.fuse(cylinder(x,y,3.45,0,h),
                     box(*px,y-3.45,y+3.45,0,h),
                     box(x-3.45,x+3.45,*py,0,h),
                     box(*px,*py,0,h)).cut(cylinder(x,y,1.30,-1,h+1))
    return one(s)

def ring(x,y,z,w,l,h,bars):
    """An inert, open outline. All CAD coordinates are in millimetres."""
    s = rounded_plate(x,x+w,y,y+l,z,z+h,1.6)
    s = s.cut(rounded_plate(x+1.2,x+w-1.2,y+1.2,y+l-1.2,z-.3,z+h+.3,.7))
    for i in range(bars):
        mid = y+l*(i+1)/(bars+1)
        s=s.fuse(box(x+.6,x+w-.6,mid-.6,mid+.6,z,z+h))
    return one(s)
# Alternate payloads. The thin outline leaves an adjacent independent lane.
# X and Y are the minimum corner of each solid. The tray floor is Z=82.2.
SAMPLES = {
    'Slim': (-12.15, -24.4, 17.,45.,12.,1),
    'Leads': (6., -21.9, 10.,40.,14.,0),
    'Wide': (-11.4,-24.4, 27.,45.,16.,2),
}

def put(k,arr):
    f=TEST/(k+'.stl')
    write(f,arr)
    check(read(f),k)
    return f

def validate():
    lifted = []
    fixed = []
    for f in sorted(WORK.glob('[0-9][0-9]-*.stl')):
        if int(f.name[:2]) in (1,2,3,4,5,6,8):
            lifted.append(put(f.stem,read(f)+[0,0,H]))
        elif f.stem!='09-Drawer':
            fixed.append(f)
    lifted.append(put('Screen',read(WORK/'parts'/'oled_screen_0.stl')+[0,0,H]))
    fixed.extend((WORK/'parts').glob('*servos*.stl'))
    spacer=WORK/'Bay-Spacer.stl'
    assert len(lifted)==8 and len(fixed)==17
    dock=WORK/'Test-Tub.stl'
    bridge=put('Raised-Bridge',read(WORK/'Test-Lintel.stl')+[0,0,H])
    fixed += [dock]
    lifted += [bridge]
    drawer=WORK/'09-Drawer.stl'
    # Original fixed body/deck to moving part checks, plus all new interfaces.
    pairs=[(a,b) for a in lifted for b in fixed]
    pairs += [(spacer,f) for f in fixed+lifted+[drawer]]
    pairs += [(drawer,f) for f in lifted]
    sweeps = [WORK/'RailSweep.stl',WORK/'GripSweep.stl']
    full = {}
    for k,(x,y,w,l,h,_) in SAMPLES.items():
        # Check solid cuboids instead of counting empty spaces inside the printed gauges.
        for label,y0 in [('Solid',y),('Travel',-96)]:
            b=box(x,x+w,y0,y+l,82.2,82.2+h)
            path=TEST/(k+label+'.stl')
            cq.exporters.export(b,str(path),tolerance=.01)
            if label=='Solid':
                full[k]=path
                pairs.append((path,drawer))
            else:
                sweeps.append(path)
    pairs.append((full['Slim'],full['Leads']))
    pairs += [(p,q) for p in sweeps for q in fixed+lifted+[spacer]]
    assert not checkset('Bay',pairs)
    compact=WORK/'Test-Lintel.stl'
    from collisions import interference
    for p in sweeps[2:]:
        assert interference((p,compact))[2]>1
    print('Control check passed. Each taller block hits the unraised bridge.')
    for k,(x,y,w,l,h,_) in SAMPLES.items():
        print(k, 'top clearance at mouth',round(90+H-(82.2+h),2),'mm')
    print('Test fit only. The open front is intentional. Wiring, fasteners, strength, actual batteries, mass and gait are excluded.')

def assembly():
    # Same body translated as one group. No change to hip positions or to the drawer.
    objects=[]
    for f in sorted(WORK.glob('[0-9][0-9]-*.stl')):
        offset=H if int(f.name[:2]) in (1,2,3,4,5,6,8) else 0
        objects.append((read(f)+[0,0,offset],f.stem))
    objects.extend((read(WORK/('Bay-'+k+'.stl')),'Bay-'+k) for k in ('Spacer','Slim','Leads'))
    assert len(objects)==22
    print('Tall assembly including spacer and two gauges, view only',
          make3mf(ROOT/'review'/'R02-Tall-Assembly-View.3mf',objects,plate=False),'mm')

def generate():
    LOC.mkdir(exist_ok=True)
    TEST.mkdir(parents=True,exist_ok=True)
    shapes={'Spacer':collar(H).translate((0,0,87))}
    for k,(x,y,w,l,h,b) in SAMPLES.items():
        shapes[k]=ring(x,y,82.2,w,l,h,b)
    items={}
    meta={}
    for k,shape in shapes.items():
        name='Bay-'+k
        m=cq_ar(name,shape)
        check(m,name)
        write(WORK/(name+'.stl'),m)
        f=LOC/(name+'.stl')
        write(f,flat(name,m))
        ar=read(f)
        check(ar,name)
        assert abs(vol(m)-vol(ar))<.1
        items[k]=ar
        meta[name]=dict(dimensions=ar.max((0,1)).round(4).tolist(),
                        sections_at_0_20=layers(ar,name,.20),volume_mm3=round(vol(ar),3),
                        sha256=hashlib.sha256(f.read_bytes()).hexdigest())
    (ROOT/'checks'/'BayGauge.json').write_text(json.dumps(meta,indent=2)+'\n')
    validate()
    assembly()
    slot=[('Spacer',62,128),('Wide',117,128),('Slim',144,128),('Leads',162.5,128)]
    addon=[(bed(items[k],x,y),'Bay-'+k) for k,x,y in slot]
    base=[(bed(read(P/(k+'.stl')),x,y),k) for k,x,y in
          [('Test-Tub',62,43),('09-Drawer',121,43),('Test-Lintel',62,83)]]
    for label,pieces in [(LABEL,base+addon),('R02-Bay-Add-On',[(ar-[8,38,0],k) for ar,k in addon])]:
        print(label,make3mf(LOC/(label+'.3mf'),pieces),'mm',len(pieces),
              'objects. Strict 3MF readback, flat placement and separation passed.')
if __name__=='__main__':generate()
