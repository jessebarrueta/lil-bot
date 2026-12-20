"""Rebuild all Radio 02 test and review files. Run without Python -O."""
from pathlib import Path
import sys,json,itertools,hashlib
from derive import geometry, check, P, WORK, ROOT, BASE
from meshdata import write, read, np,vol
from plates import make3mf
from collisions import audit
from scipy.spatial.transform import Rotation
from collections import Counter

def rotation(k):
    if k in ('Test-Lintel','Test-Ankle'):return 'x',180
    if k.startswith(('03-Visor','06-Cheek')):return 'y',-90
    if k.startswith('10-Hip'):return 'y',-90
    if k.startswith(('11-Thigh','12-Shin')):return 'x',90 if k.endswith('L') else -90
    if k.startswith(('13-Rocker','14-Toe')):return 'y',-90
    return 'z',0
def flat(k,a):
    axis,angle=rotation(k)
    q=(a@Rotation.from_euler(axis,angle,degrees=True).as_matrix().T)
    q-=q.min((0,1))
    return q.astype('<f4').astype(float)
def bed(f,x,y):
    return f+np.array([x,y,0])-f.max((0,1))*[.5,.5,0]
def layers(ar,k,h):
    # Check a cross-section near each layer midpoint. Work in edge indices to avoid rounding.
    p,t=np.unique(ar.reshape(-1,3),axis=0,return_inverse=True)
    t=t.reshape(-1,3)
    count=0
    for z in np.arange(.5*h,ar[:,:,2].max()-0.00003,h):
        z+=.000013
        a=t[(ar[:,:,2].min(1)<z)&(ar[:,:,2].max(1)>z)]
        assert len(a), (k,z)
        b=np.roll(a,-1,axis=1)
        cuts=(p[a,2]<z)!=(p[b,2]<z)
        assert (cuts.sum(axis=1)==2).all()
        a,b=a[cuts],b[cuts]
        idx=np.minimum(a,b)*len(p)+np.maximum(a,b)
        assert np.all(np.unique(idx,return_counts=True)[1]==2),(k,z)
        count+=1
    return count
def printset(a,t,ref):
    review=ROOT/'review'
    review.mkdir(exist_ok=True)
    manifest={}
    pieces={}
    for k,v in {**a,**t}.items():
        ar=flat(k,v)
        p=(P if k.startswith(('Test-','09-')) else review)/(k+'.stl')
        write(p,ar)
        ar=read(p)
        check(ar,k)
        assert abs(vol(ar)-vol(v))<.1 and ar[:,:,2].min()==0.
        h=.16 if k.startswith('13-') else .20
        manifest[k]=dict(path=str(p.relative_to(ROOT)),dimensions=ar.max((0,1)).round(4).tolist(),
            solid_mm3=round(vol(ar),2),rotation=rotation(k),section_mm=h,sections=layers(ar,k,h),
            sha256=hashlib.sha256(p.read_bytes()).hexdigest())
        pieces[k]=ar
    packs={'Lil-Bot-v1.4-Fit-Test.3mf':[('Test-Tub',64,80),('09-Drawer',121,80),('Test-Lintel',64,122)],
           'R02-Ankle-Fit.3mf':[('Test-Rocker',75,90),('Test-Ankle',105,90)],
           'R02-SG90-Gauge.3mf':[('Test-Servo',90,90)],
           'Lil-Bot-v1.4-Side-Drawer.3mf':[('01-Shell',50,61),('07-LowerTub',129,61),('09-Drawer',90,135)]}
    for name,layout in packs.items():
        group=[(bed(pieces[k],x,y),k) for k,x,y in layout]
        print(name,make3mf(P/name,group),'mm |',len(group),'object(s). Strict 3MF, flat placement, volume, closed contours pass.')
    print('Individually verified',len(pieces),'single-component meshes including',len(a),'robot parts.')
    print('Total nominal printed solid volume for the 19 robot parts',round(sum(vol(f) for f in a.values())/1000,2),'cc.')
    (ROOT/'checks').mkdir(exist_ok=True)
    (ROOT/'checks'/'manifest.json').write_text(json.dumps(dict(source_commit=BASE,sources=ref,parts=manifest),indent=2)+'\n')
    make3mf(review/'R02-Assembly-View.3mf',[(v,k) for k,v in a.items()],plate=False)
    print('Assembly positions verified in viewing 3MF. Do not slice the assembly view.')
if __name__=='__main__':
    a,t,ref=geometry(Path(sys.argv[1]) if len(sys.argv)>1 else ROOT.parents[1]/'dist'/'assets')
    printset(a,t,ref)
    audit()
