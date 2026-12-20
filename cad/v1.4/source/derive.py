"""Generate Radio / 02 v1.4 B candidate parts from the pinned visual meshes.
Run build.py as described in the README. No network access is needed."""
from pathlib import Path
import subprocess, concurrent.futures
import cadquery as cq
from drawer import tray,gauge,servo_sizer,ORIGIN
from meshdata import read, write, np, vol, boundary, comps,extract
ROOT=Path(__file__).resolve().parents[1]
WORK=ROOT/'work'
SOURCE=ROOT/'source'
P=ROOT/'print'
STEP=ROOT/'step'
BASE='4cc4908933209cf8965cbe1d41b400e90d966142'
def csg(arg):
    name,side=arg
    p=WORK/(name+side+'.stl')
    cmd=['openscad','--export-format','binstl','-D',f'which="{name}"',
         '-D', f'side="{side}"','-o',str(p),str(SOURCE/'parts.scad')]
    r=subprocess.run(cmd,capture_output=True,text=True)
    assert r.returncode==0 and 'ERROR' not in r.stderr and 'Simple:        yes' in r.stderr, (arg,r.stderr)
    return read(p)
def check(ar,k):
    assert np.isfinite(ar).all()
    assert vol(ar)>1 and not boundary(ar),(k,boundary(ar),vol(ar))
    assert len(comps(ar))==1,k
    m=np.linalg.norm(np.cross(ar[:,1]-ar[:,0],ar[:,2]-ar[:,0]),axis=1)
    assert m.min()>1e-9,(k,m.min())
def cq_ar(name,solid):
    f=STEP/(name+'.step')
    cq.exporters.export(solid,str(f))
    v=cq.importers.importStep(str(f)).val()
    assert v.isValid() and abs(solid.Volume()-v.Volume())<.003
    points,faces=solid.tessellate(.015,.12)
    ar=np.array([q.toTuple() for q in points]).round(6)[np.array(faces)]
    assert abs(vol(ar)-v.Volume())<1
    return ar
def geometry(src):
    WORK.mkdir(exist_ok=True)
    P.mkdir(exist_ok=True)
    STEP.mkdir(exist_ok=True)
    ref=extract(src,WORK)
    print('Radio / 02 | verified all',len(ref),'SHA-256 entries. Separated',sum(r['solids'] for r in ref.values()),'solids.')
    gen=[(k,'L') for k in ['base','shell','dock','bridge','visor','deck','socket','key']]+[(k,s) for k in ['leg','foot','hip'] for s in 'LR']
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        x={''.join(item):ar for item,ar in zip(gen,pool.map(csg,gen))}
    def original(k):
        return read(WORK/'parts'/(k+'.stl'))
    a={
        '01-Shell':x['shellL'],'02-Lid':original('torso_cream_1'),
        '03-Visor':x['visorL'],'04-Dial':original('torso_dial_0'),
        '05-Indicator':original('torso_dial_indicator_0'),
        '06-Cheek':original('torso_teal_0')+[.50,0,0],
        '07-LowerTub':x['baseL'],'08-Deck':x['deckL'],
        '09-Drawer':cq_ar('09-Drawer',tray())+ORIGIN,
    }
    for side in 'LR':
        a.update({'10-Hip-'+side:x['hip'+side],'11-Thigh-'+side:original('thigh_'+side+'_0'),
                  '12-Shin-'+side:x['leg'+side],'13-Rocker-'+side:x['foot'+side],
                  '14-Toe-'+side:original('toe_'+side+'_0')})
    test={'Test-Rocker':x['socketL'],'Test-Ankle':x['keyL'],'Test-Tub':x['dockL'],'Test-Lintel':x['bridgeL'],
          'Test-Gauge':cq_ar('Test-Gauge',gauge())+ORIGIN+np.array([15.9,8.9,1.6]),
          'Test-Servo':cq_ar('Test-Servo',servo_sizer())}
    for k,v in {**a,**test}.items():
        check(v,k)
        write(WORK/(k+'.stl'),v)
    return a,test,ref
