"""Make an optional installed reference STEP from a Lil-Bot repository checkout."""
import sys, tempfile, zipfile
from pathlib import Path
import cadquery as cq
from drawer import FULL, ORIGIN, print_parts, box
from check_fit import brep, overlap
from build import ROOT

def installed(repo,output):
    src=repo/'cad/v1.3/Duckbert_v1_3.FCStd'
    trim=repo/'design/studio/assembled'
    shoes=repo/'cad/v1.3/step/shoes'
    cream=(.875,.788,.635)
    black=(.035,.053,.061)
    orange=(.99,.241,.031)
    board=(.082,.282,.255)
    ivory=(.975,.91,.75)
    blue=(.033,.185,.41)
    parts={}
    with tempfile.TemporaryDirectory() as work,zipfile.ZipFile(src) as fp:
        for fn in fp.namelist():
            if not fn.endswith('.Shape.brp') or '/' in fn: continue
            name=fn.split('.')[0]
            if name in {'_0_fit_coupon','_5_lipo_cassette','battery_lipo_65x55x10','_2_trunk_lid'}: continue
            path=Path(work)/fn
            path.write_bytes(fp.read(fn))
            col=cream if name.startswith('_') else (ivory if 'horn' in name or 'eye' in name else
                board if 'envelope' in name else black if 'screen' in name else blue)
            parts[name.lstrip('_')]=(brep(path),col)
    def load(path): return cq.importers.importStep(str(path)).val()
    for name,col in [('01_radio_lid',cream),('02_visor_bezel',black),('03_side_grille',cream),('04_dial_cap',orange)]:
        parts[name]=(load(trim/(name+'.step')),col)
    parts['03_side_grille_opposite']=(parts['03_side_grille'][0].mirror('XZ'),cream)
    for name in ('01_rocker_shoe','02_rear_gate'):
        body=load(shoes/(name+'.step'))
        for suffix,y in [('L',32.5),('R',-32.5)]:
            parts[name+'_'+suffix]=(body.translate((0,y,0)),black)
    frame,drawer=print_parts(FULL)
    frame=frame.translate(ORIGIN)
    drawer=drawer.translate((0,0,2.4)).translate(ORIGIN)
    sweep=box(8,73,-64,59.9,2.4,12.6).translate(ORIGIN)
    for name,(s,col) in parts.items():
        assert s.isValid(),name
        assert overlap(s,frame)<1e-4,name
        assert overlap(s,sweep)<1e-4,name
    print('Closed frame and sliding envelope checked against',len(parts),'surrounding parts.')
    parts['15_fixed_frame']=(frame,cream)
    parts['16_sliding_drawer']=(drawer,orange)
    assembly=cq.Assembly(name='LilBot_Radio_14A')
    for name,(p,rgb) in parts.items():
        assembly.add(p,name=name,color=cq.Color(*rgb))
    output.parent.mkdir(exist_ok=True,parents=True)
    assembly.export(str(output), mode='default')
    model=load(output)
    assert model.isValid()
    count=sum(len(s.Solids()) for s,c in parts.values())
    assert len(model.Solids())==count
    print('Installed STEP readback:',count,'valid solids. No battery, leads, small hardware or shoe keys.')
if __name__=='__main__':
    repo=Path(sys.argv[1]).resolve()
    out=Path(sys.argv[2]) if len(sys.argv)>2 else ROOT/'reference'/'Lil-Bot-v1.4-Installed.step'
    installed(repo,out)
