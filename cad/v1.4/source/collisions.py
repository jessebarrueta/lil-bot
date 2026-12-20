"""Closed solid intersection checks using OpenSCAD's CGAL backend."""
import csv,itertools, tempfile, subprocess, concurrent.futures
from meshdata import *
from pathlib import Path
import cadquery as cq
from drawer import tray,gauge,box,ORIGIN,profile
from derive import ROOT,WORK,cq_ar

def interference(pair):
    a,b=pair
    with tempfile.TemporaryDirectory() as tmp:
        path=Path(tmp)
        (path/'try.scad').write_text(f'intersection() {{ import("{a.resolve().as_posix()}"); import("{b.resolve().as_posix()}"); }}')
        r=subprocess.run(['openscad','--export-format','binstl','-o','vol.stl','try.scad'],cwd=tmp,capture_output=True,text=True)
        if 'ERROR' in r.stderr: raise RuntimeError((a.name,b.name,r.stderr))
        if (path/'vol.stl').exists():
            f=read(path/'vol.stl')
            return a.stem,b.stem,float(abs(vol(f)))
        if 'empty' in r.stderr:return a.stem,b.stem,0.
        raise RuntimeError((a.name,b.name,r.stderr))
def broad(p):
    a=read(p)
    return a.min((0,1)),a.max((0,1))
def checkset(name,pairs):
    ranges={p:broad(p) for p in set(q for pair in pairs for q in pair)}
    def candidate(a,b):
        x,y=ranges[a]
        u,v=ranges[b]
        return (np.minimum(y,v)-np.maximum(x,u)>.00005).all()
    keep=[pair for pair in pairs if candidate(*pair)]
    with concurrent.futures.ThreadPoolExecutor(5) as pool:
        rows=list(pool.map(interference,keep))
    bad=[r for r in rows if r[2]>.001]
    print(name, len(pairs),'pairs,',len(keep),'narrow-phase checks,',len(bad),'volumetric clashes above 0.001 cubic mm.',flush=True)
    (ROOT/'checks').mkdir(exist_ok=True)
    with (ROOT/'checks'/(name+'.csv')).open('w',newline='') as f:
        csv.writer(f).writerows([('A','B','intersection_mm3')]+[(a,b,round(v,6)) for a,b,v in rows])
    if bad: print(bad,flush=True)
    return bad
def audit():
    # Simulated hardware is checked separately from true purchased components.
    items=sorted(WORK.glob('[0-9][0-9]-*.stl'))
    extras=sorted((WORK/'parts').glob('*servos*.stl'))+[WORK/'parts'/'oled_screen_0.stl']
    assert len(items)==19 and len(extras)==7
    bad=checkset("Neutral",list(itertools.combinations(items,2))+list(itertools.product(items,extras)))
    actual=[p for p in items+extras if '09-Drawer' not in p.name]
    test=[WORK/'Test-Tub.stl',WORK/'Test-Lintel.stl']
    for p in sorted(WORK.glob('Test-*.stl')): assert not boundary(read(p))
    # The first envelope includes the full tray, lip, off-center gauge and moving pad.
    # Use the smaller closed profile for inboard travel, not a cuboid through the rails.
    path=profile([(-20.8,0),(20.8,0),(20.8,1.2),(19.2,2.8),(19.2,7.6),(-19.2,7.6),(-19.2,2.8),(-20.8,1.2)],-96,23.2).translate((0,0,80.6))
    front=box(-8.4,19.2,-96,-28.4,80.6,89.4)
    sample=box(-12.9,17.1,-96,20.1,82.2,89.2)
    # Conservative rectangular envelope under the service slot. A released catch stays inside.
    for n,s in [('RailSweep',path),('GripSweep',front),('GaugeSweep',sample)]:
        cq.exporters.export(s,str(WORK/(n+'.stl')),tolerance=.01)
    moves=[WORK/(n+'.stl') for n in ('RailSweep','GripSweep','GaugeSweep')]
    bad+=checkset('Extraction',list(itertools.product(moves,actual+test))+
                  list(itertools.product([WORK/'09-Drawer.stl'],test))+
                  [(WORK/'Test-Gauge.stl',WORK/'09-Drawer.stl')])
    bad+=checkset('Ankle', [(WORK/'Test-Rocker.stl',WORK/'Test-Ankle.stl')])
    # Test the actual catch against the tub in two positions just around the retention limit.
    drawer=read(WORK/'09-Drawer.stl')
    for label,dy in [('Takeup',-.48),('Latched',-.55),('Stop',.05)]:
        write(WORK/(label+'.stl'),drawer+[0,dy,0])
        _,_,v=interference((WORK/(label+'.stl'),WORK/'07-LowerTub.stl'))
        assert (v<.001 if label=='Takeup' else v>.001),(label,v)
    print('Catch clears at 0.48 mm pull, catches by 0.55 mm, stops at 0.05 mm past home. Force and release remain physical tests.')
    assert not bad,bad
    print('The test pieces share the closed drawer and insertion path. Neutral checks exclude screws, live wiring, non-print hardware details, and moving legs.')
if __name__=='__main__':audit()
