"""Geometry-only 3MF writer with strict readback. All inputs in millimetres."""
from zipfile import ZipFile, ZIP_DEFLATED, ZipInfo
import xml.etree.ElementTree as ET
import numpy as np
from meshdata import boundary,vol
M3='http://schemas.microsoft.com/3dmanufacturing/core/2015/02'
R='http://schemas.openxmlformats.org/package/2006/relationships'
EXT='http://schemas.openxmlformats.org/package/2006/content-types'
def make3mf(path,parts,plate=True):
    model=ET.Element('model',{'unit':'millimeter','xml:lang':'en-US','xmlns':M3})
    ET.SubElement(model,'metadata',name='Title').text=path.stem
    ET.SubElement(model,'metadata',name='Description').text='Radio 02 / v1.4 B. Millimetres. ' + ('Keep separate, keep Z up.' if plate else 'REFERENCE IN ASSEMBLY POSITION. DO NOT SLICE.') + ''
    res=ET.SubElement(model,'resources')
    build=ET.SubElement(model,'build')
    for k,(s,name) in enumerate(parts,1):
        item=ET.SubElement(res,'object',id=str(k),type='model',name=name)
        msh=ET.SubElement(item,'mesh')
        v=ET.SubElement(msh,'vertices')
        tr=ET.SubElement(msh,'triangles')
        pts,ids=np.unique(s.reshape(-1,3),axis=0,return_inverse=True)
        ids=ids.reshape(-1,3)
        # Local coordinates around the object's XY center and separate item placements.
        x,y,_=(pts.min(axis=0)+pts.max(axis=0))*.5
        for a,b,c in pts:
            ET.SubElement(v,'vertex',x='%.8f'%(a-x),y='%.8f'%(b-y),z='%.8f'%c)
        for a,b,c in ids: ET.SubElement(tr,'triangle',v1=str(a),v2=str(b),v3=str(c))
        ET.SubElement(build,'item',objectid=str(k),transform='1 0 0 0 1 0 0 0 1 %.8f %.8f 0'%(x,y))
    types=ET.Element('Types',xmlns=EXT)
    ET.SubElement(types,'Default',Extension='rels',ContentType='application/vnd.openxmlformats-package.relationships+xml')
    ET.SubElement(types,'Default',Extension='model',ContentType='application/vnd.ms-package.3dmanufacturing-3dmodel+xml')
    rels=ET.Element('Relationships',xmlns=R)
    ET.SubElement(rels,'Relationship',Id='rel0',Type='http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel',Target='/3D/3dmodel.model')
    with ZipFile(path,'w') as z:
        for name,root in [('[Content_Types].xml',types),('_rels/.rels',rels),('3D/3dmodel.model',model)]:
            z.writestr(ZipInfo(name),ET.tostring(root,encoding='UTF-8',xml_declaration=True),compress_type=ZIP_DEFLATED)
    return verify3mf(path,parts,plate)
def verify3mf(path,parts,plate):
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
    assert n==len(parts)
    with ZipFile(path) as z:
        root=ET.fromstring(z.read('3D/3dmodel.model'))
    assert root.attrib['unit']=='millimeter'
    objects=root.findall('./{*}resources/{*}object')
    items=root.findall('./{*}build/{*}item')
    assert len(items)==len(objects)==n

    bounds=[]
    for item,(ar,name) in zip(items,parts):
        obj=next(o for o in objects if o.get('id')==item.get('objectid'))
        pts=np.array([[float(q.get(k)) for k in 'xyz'] for q in obj.findall('.//{*}vertex')])
        faces=np.array([[int(q.get(k)) for k in ('v1','v2','v3')] for q in obj.findall('.//{*}triangle')])
        tr=np.fromstring(item.get('transform'),sep=' ').reshape(4,3)
        pts=pts@tr[:3,:]+tr[3,:]
        assert np.max(abs(pts[faces]-ar))<1e-5
        assert not boundary(pts[faces]) and vol(pts[faces])>0
        a=pts.min(axis=0)
        b=pts.max(axis=0)
        if plate:
            assert abs(a[2])<1e-5 and (a[:2]>3).all() and (b[:2]<177).all()
            for c,d in bounds:
                assert max(*(c-b)[:2],*(a-d)[:2])>=4
        bounds.append((a,b))
    return np.round(np.max([b for a,b in bounds],axis=0)-np.min([a for a,b in bounds],axis=0),3)
