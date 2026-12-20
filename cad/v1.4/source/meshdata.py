from pathlib import Path
import numpy as np, struct, hashlib, json, collections
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

def read(p):
    data=p.read_bytes()
    return np.frombuffer(data[84:],dtype=[("n","<3f"),("v","<(3,3)f"),("other","<u2")])["v"].astype(float)
def write(p,ar):
    p.parent.mkdir(parents=True,exist_ok=True)
    ar=ar.astype('<f4')
    n=np.cross(ar[:,1]-ar[:,0],ar[:,2]-ar[:,0]);n/=np.maximum(np.linalg.norm(n,axis=1)[:,None],1.e-12)
    d=np.zeros(len(ar),dtype=[("n","<3f"),("v","<(3,3)f"),("other","<u2")])
    d["n"]=n;d["v"]=ar
    p.write_bytes(b'Radio 02 / mm'.ljust(80,b' ')+struct.pack('<I',len(ar))+d.tobytes())
def comps(tri,eps=5):
    p,i=np.unique(tri.reshape(-1,3).round(eps),axis=0,return_inverse=True)
    i=i.reshape(-1,3)
    edges=np.vstack([i[:,[0,1]],i[:,[1,2]],i[:,[2,0]]])
    graph=coo_matrix((np.ones(len(edges)),(edges[:,0],edges[:,1])),shape=(len(p),len(p)))
    count,l=connected_components(graph,directed=False)
    return sorted([tri[l[i[:,0]]==j] for j in range(count)],key=lambda a:-abs(vol(a)))
def vol(ar):
    a,b,c=ar.transpose(1,0,2)
    return (a*np.cross(b,c)).sum()/6
def boundary(a):
    _,i=np.unique(a.reshape(-1,3),axis=0,return_inverse=True)
    t=i.reshape(-1,3)
    c=collections.Counter((u,v) for i,j,k in t for u,v in ((i,j),(j,k),(k,i)))
    return sum(n!=1 or c[v,u]!=1 for (u,v),n in c.items())
def vec(a):
    return ','.join('%.3g'%x if abs(x)>100 else str(round(float(x),3)) for x in a)
def desc(co):
    low=co.min((0,1));high=co.max((0,1))
    return '%s  [%s] to [%s] V=%.3f E=%s'% (vec(high-low),vec(low),vec(high),vol(co)/1000,boundary(co))

def split(tri):
    """Connect triangles only over edges used twice. Break seams shared by touching solids."""
    v,i=np.unique(tri.reshape(-1,3),axis=0,return_inverse=True)
    t=i.reshape(-1,3)
    adj=collections.defaultdict(list)
    for f,(a,b,c) in enumerate(t):
        for j,k in ((a,b),(b,c),(c,a)):
            adj[min(j,k),max(j,k)].append(f)
    pairs=[e for e in adj.values() if len(e)==2]
    count,l=connected_components(coo_matrix((np.ones(len(pairs)),np.array(pairs).T),
                                           shape=(len(tri),len(tri))),directed=False)
    return sorted([tri[l==j] for j in range(count)],key=lambda a:-abs(vol(a)))

def extract(orig,work):
    ref=json.loads((orig/'provenance.json').read_text())
    folder=orig/'meshes' if (orig/'meshes').exists() else orig
    assert ref['cad_revision']=='radio_02_solidcraft' and len(ref['mesh_sha256'])==20
    report={}
    for fn,digest in sorted(ref['mesh_sha256'].items()):
        assert Path(fn).name==fn and fn.startswith('r02_mj_') and fn.endswith('.stl')
        f=folder/fn
        assert hashlib.sha256(f.read_bytes()).hexdigest()==digest,f
        tri=read(f)
        parts=split(tri)
        for k,ar in enumerate(parts):
            assert not boundary(ar) and vol(ar)>0
            write(work/'parts'/(f.stem[7:]+'_'+str(k)+'.stl'),ar)
        report[fn]=dict(sha256=digest,solids=len(parts))
    return report
