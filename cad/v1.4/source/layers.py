"""Audit STL layers at 0.20 mm. This checks sections, not extrusion toolpaths."""
from pathlib import Path
from collections import Counter
import numpy as np

def layers(path,height=.2):
    raw=path.read_bytes()
    faces=np.frombuffer(raw[84:],dtype=[('n','<3f'),('v','<(3,3)f'),('a','<u2')])['v'].astype(float)
    assert len(faces)==int.from_bytes(raw[80:84],'little')
    top=faces[:,:,2].max()
    count=0
    for z in np.arange(.5*height,top,height):
        # Mid-plane on each layer, slightly offset to avoid exact coincidences.
        plane=z+.00013
        tri=faces[(faces[:,:,2].min(1)<plane)&(faces[:,:,2].max(1)>plane)]
        assert len(tri)
        a=tri;b=np.roll(a,-1,axis=1)
        cut=(a[:,:,2]<plane)!=(b[:,:,2]<plane)
        assert np.all(cut.sum(axis=1)==2)
        a,b=a[cut],b[cut]
        points=(a+(b-a)*((plane-a[:,2])/(b[:,2]-a[:,2]))[:,None])[:,:2]
        p=Counter(map(tuple,np.round(points,8)))
        assert set(p.values())=={2},(path,plane,[(k,v) for k,v in p.items() if v!=2][:3])
        count+=1
    print(path.name,'|',count,'layers, all occupied with closed contours at',height,'mm')
if __name__=='__main__':
    for path in sorted((Path(__file__).resolve().parents[1]/'print').glob('*.stl')): layers(path)
