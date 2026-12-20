"""Build from solid CAD and check every delivered file. Python 3.12."""
from collections import Counter
import struct
from pathlib import Path
from zipfile import ZipFile,ZIP_DEFLATED,ZipInfo
import xml.etree.ElementTree as ET
import numpy as np
import cadquery as cq
from drawer import TEST, FULL, FLOOR, layout, print_parts, gauge

ROOT=Path(__file__).resolve().parents[1]
M3='http://schemas.microsoft.com/3dmanufacturing/core/2015/02'
R='http://schemas.openxmlformats.org/package/2006/relationships'
EXT='http://schemas.openxmlformats.org/package/2006/content-types'
def mesh(s):
    v,t=s.tessellate(.015,.12)
    pts,ind=np.unique(np.round([p.toTuple() for p in v],5),axis=0,return_inverse=True)
    faces=ind.reshape(-1)[np.asarray(t)]
    check(pts,faces,s.Volume())
    return pts,faces
def check(pts,faces,volume):
    assert np.isfinite(pts).all()
    assert len(np.unique(np.sort(faces,axis=1),axis=0))==len(faces)
    e=Counter((int(u),int(v)) for a,b,c in faces for u,v in ((a,b),(b,c),(c,a)))
    assert all(n==1 and e[v,u]==1 for (u,v),n in e.items())
    a,b,c=np.transpose(pts[faces],(1,0,2))
    assert np.linalg.norm(np.cross(b-a,c-a),axis=1).min()>1e-7
    v=np.sum(a*np.cross(b,c))/6.
    assert v>0 and abs(v-volume)/volume<.0005
    return v

def stl(path,solid):
    pts,ids=mesh(solid)
    tri=pts[ids].astype('<f4')
    n=np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])
    n/=np.linalg.norm(n,axis=1)[:,None]
    d=np.empty(len(tri),dtype=[('n','<3f'),('v','<(3,3)f'),('a','<u2')])
    d['n']=n;d['v']=tri;d['a']=0
    path.write_bytes(b'Lil-Bot 1.4 A | mm | print flat'.ljust(80,b' ')+struct.pack('<I',len(tri))+d.tobytes())
    loaded=np.frombuffer(path.read_bytes()[84:],dtype=d.dtype)['v'].astype(float)
    p,f=np.unique(loaded.reshape(-1,3),axis=0,return_inverse=True)
    check(p,f.reshape(-1,3),solid.Volume())
    assert abs(p[:,2].min())<.0001

def make3mf(path,size,parts):
    model=ET.Element('model',{'unit':'millimeter','xml:lang':'en-US','xmlns':M3})
    ET.SubElement(model,'metadata',name='Title').text=path.stem
    ET.SubElement(model,'metadata',name='Description').text='Lil-Bot v1.4 A. Two separate solids. Keep Z up. PLA at 100 percent.'
    res=ET.SubElement(model,'resources')
    build=ET.SubElement(model,'build')
    for k,(s,name) in enumerate(zip(parts,['Frame','Drawer']),1):
        item=ET.SubElement(res,'object',id=str(k),type='model',name=size.name+' '+name)
        msh=ET.SubElement(item,'mesh')
        v=ET.SubElement(msh,'vertices')
        tr=ET.SubElement(msh,'triangles')
        pts,ids=mesh(s)
        # Local coordinates around the object's XY center and separate item placements.
        x,y,_=(pts.min(axis=0)+pts.max(axis=0))*.5
        for a,b,c in pts:
            ET.SubElement(v,'vertex',x='%.5f'%(a-x),y='%.5f'%(b-y),z='%.5f'%c)
        for a,b,c in ids: ET.SubElement(tr,'triangle',v1=str(a),v2=str(b),v3=str(c))
        ET.SubElement(build,'item',objectid=str(k),transform='1 0 0 0 1 0 0 0 1 %.4f %.4f 0'%(x,y))
    types=ET.Element('Types',xmlns=EXT)
    ET.SubElement(types,'Default',Extension='rels',ContentType='application/vnd.openxmlformats-package.relationships+xml')
    ET.SubElement(types,'Default',Extension='model',ContentType='application/vnd.ms-package.3dmanufacturing-3dmodel+xml')
    rels=ET.Element('Relationships',xmlns=R)
    ET.SubElement(rels,'Relationship',Id='rel0',Type='http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel',Target='/3D/3dmodel.model')
    with ZipFile(path,'w') as z:
        for name,root in [('[Content_Types].xml',types),('_rels/.rels',rels),('3D/3dmodel.model',model)]:
            z.writestr(ZipInfo(name),ET.tostring(root,encoding='UTF-8',xml_declaration=True),compress_type=ZIP_DEFLATED)
    return verify3mf(path,parts)
def verify3mf(path,parts):
    import lib3mf
    w=lib3mf.get_wrapper()
    mo=w.CreateModel()
    reader=mo.QueryReader('3mf')
    reader.SetStrictModeActive(True)
    reader.ReadFromFile(str(path))
    assert reader.GetWarningCount()==0
    it=mo.GetMeshObjects()
    n=0
    while it.MoveNext():
        obj=it.GetCurrentMeshObject()
        assert obj.IsManifoldAndOriented() and obj.IsValid()
        n+=1
    assert n==2
    with ZipFile(path) as z:
        root=ET.fromstring(z.read('3D/3dmodel.model'))
    assert root.attrib['unit']=='millimeter'
    objects=root.findall('./{*}resources/{*}object')
    items=root.findall('./{*}build/{*}item')
    assert len(items)==len(objects)==2
    bounds=[]
    for item,sh in zip(items,parts):
        obj=next(o for o in objects if o.get('id')==item.get('objectid'))
        pts=np.array([[float(q.get(k)) for k in 'xyz'] for q in obj.findall('.//{*}vertex')])
        faces=np.array([[int(q.get(k)) for k in ('v1','v2','v3')] for q in obj.findall('.//{*}triangle')])
        tr=np.fromstring(item.get('transform'),sep=' ').reshape(4,3)
        pts=pts@tr[:3,:]+tr[3,:]
        check(pts,faces,sh.Volume())
        a=pts.min(axis=0);b=pts.max(axis=0)
        assert a[2]==0 and (a[:2]>3).all() and (b[:2]<177).all()
        bounds.append((a,b))
    a,b=bounds[0];c,d=bounds[1]
    assert max(*(c-b)[:2],*(a-d)[:2])>=5
    return np.round(np.maximum(b,d)-np.minimum(a,c),3)

def make(size):
    ps=ROOT/'print'
    cad=ROOT/'step'
    ps.mkdir(exist_ok=True);cad.mkdir(exist_ok=True)
    parts=print_parts(size)
    flat=layout(size,parts)
    path=ps/('Lil-Bot-v1.4-'+('Fit-Test' if size.coupon else 'Side-Drawer')+'.3mf')
    bounds=make3mf(path,size,flat)
    print(path.name,'plate extents',bounds,'mm')
    assy=cq.Assembly(name=size.name+'_Side_Drawer_1_4_A')
    for name,s,index,color in zip(('Frame','Drawer'),parts,(0,1),[(.88,.80,.66),(.94,.32,.08)]):
        bb=s.BoundingBox()
        stl(ps/(size.name+'-'+name+'.stl'),s.translate((-bb.xmin,-bb.ymin,0)))
        placed=s.translate((0,0,index*FLOOR)).translate(size.shift)
        assy.add(placed,name=name,color=cq.Color(*color))
        step=cad/(size.name+'-'+name+'.step')
        cq.exporters.export(placed,str(step))
        check_shape=cq.importers.importStep(str(step)).val()
        assert check_shape.isValid() and len(check_shape.Solids())==1
        assert abs(check_shape.Volume()-s.Volume())<.02
        print(name,np.round([bb.xlen,bb.ylen,bb.zlen],3),'mm',round(s.Volume(),2),'mm^3')
    step=cad/(size.name+'-Assembly.step')
    assy.export(str(step), mode='default')
    check_shape=cq.importers.importStep(str(step)).val()
    assert len(check_shape.Solids())==2 and check_shape.isValid()
    assert abs(sum(s.Volume() for s in parts)-check_shape.Volume())<.02
    assert parts[0].intersect(parts[1].translate((0,0,FLOOR))).Volume()<.0001
    print('Pass: STL and 3MF meshes, layout, 2 independent solids, STEP readback, closed fit.')
if __name__=='__main__':
    for size in (TEST,FULL): make(size)
    block=gauge()
    b=block.BoundingBox()
    assert np.allclose([b.xlen,b.ylen,b.zlen],[52,42,8])
    stl(ROOT/'print'/'Optional-Gauge.stl',block)
    print('Optional hollow sizing gauge 52 x 42 x 8 mm,',round(block.Volume(),2),'mm^3. Mesh pass.')
