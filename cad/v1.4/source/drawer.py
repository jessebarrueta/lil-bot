"""Lil-Bot Radio / 02, v1.4 B. Millimetres, right-hand assembly frame.
The 41.6 x 56 drawer fits the rails cut in parts.scad. The left spring profile
is shared with the v1.4 A test. The shorter front fits below the grille.
"""
import cadquery as cq
ORIGIN=(-28.8,-32.8,80.6)
LEFT=9.2
TOOTH=8.
PIVOT_Y=30.9
FIT=.40

def box(x0,x1,y0,y1,z0,z1):
    return cq.Solid.makeBox(x1-x0,y1-y0,z1-z0,cq.Vector(x0,y0,z0))
def cylinder(x,y,r,z0,z1):
    return cq.Solid.makeCylinder(r,z1-z0,cq.Vector(x,y,z0))
def plan(pts,z0,z1):
    return cq.Workplane('XY',origin=(0,0,z0)).polyline(pts).close().extrude(z1-z0).val()
def profile(pts,y0,y1):
    return cq.Workplane('XZ',origin=(0,y1,0)).polyline(pts).close().extrude(y1-y0).val()
def side(pts,x0,x1):
    return cq.Workplane('YZ',origin=(x0,0,0)).polyline(pts).close().extrude(x1-x0).val()
def one(p):
    p=p.clean()
    assert p.isValid() and len(p.Solids())==1
    return p.Solids()[0]
def rounded_plate(x0,x1,y0,y1,z0,z1,r):
    return cq.Workplane('XY').newObject([box(x0,x1,y0,y1,z0,z1)]).edges('|Z').fillet(r).val()

def hook_and_pad():
    # Prints flat in XY, with paths running along the 1.6 mm cantilever.
    hook=plan([(9.6,.7),(17.7,.7),(18,1),(18,3.35),(17.7,3.65),
               (11.2,3.65),(11.2,32.9),(9.6,32.9),
               (9.6,8.6),(TOOTH,5.4),(TOOTH,4.4),(9.6,4.4)],0,7.6)
    for x in (10.6,12.6,14.6,16.6):
        hook=hook.fuse(plan([(x-.65,.8),(x-.35,.15),(x+.35,.15),(x+.65,.8)],0,7.6))
    # Release direction, visible from above on the standalone test.
    hook=hook.cut(plan([(10.3,1.7),(14.8,1.7),(14.8,1.0),(17,2.15),(14.8,3.3),
                        (14.8,2.6),(10.3,2.6)],7,8))
    return hook

def tray(fit=FIT):
    r,end=48.4,56.0
    # Both profiles use the same load-bearing surfaces. First-layer 0.4 relief.
    xl,xr=7.6+fit,r+1.6-fit
    plate=profile([(xl+.4,0),(xr-.4,0),(xr,.4),(xr,1.2),(xr-1.6,2.8),
                   (xr-2.8,2.8),(xr-2.8,1.6),(xl+2.8,1.6),(xl+2.8,2.8),
                   (xl+1.6,2.8),(xl,1.2),(xl,.4)],0,end)
    # Free the latch side of the runner. The opposite runner stays full-length.
    plate=plate.cut(box(0,13.8,-1,PIVOT_Y,-1,12),box(0,20.4,-1,5.8,-1,12))
    tray=plate.fuse(box(r-fit-1.6,r-fit,0,end,1.6,7.6),
                    box(13.8,15.4,5.8,end,1.6,7.6),
                    box(LEFT+fit,15.4,PIVOT_Y,end,1.6,7.6),
                    box(13.8,22,5.8,7.4,1.6,7.6),
                    box(20.4,22,4.4,6.4,1.6,7.6),
                    box(20.4,r-fit,0,4.4,1.6,8.8),
                    box(14.,r-fit,end-1.6,end,1.6,7.6))
    # Fill the blended end of the spring slot to the full hinge height.
    tray=tray.fuse(hook_and_pad(),box(9.6,15.4,PIVOT_Y,33,0,7.6))
    tray=tray.cut(cylinder(12.5,PIVOT_Y,1.3,-1,9))
    # Thumb recess and lip. The 45° return ends in a 0.55 mm fingernail ledge.
    tray=tray.cut(side([(-1,1.0),(1.8,1.0),(2.8,2),(2.8,4.9),
                        (.55,7.15),(-1,7.15)],25,44))
    # Bevel the two leading corners. The end face itself is the hard stop.
    for x,s in ((xl,1),(xr,-1)):
        tray=tray.cut(plan([(x-s*2,end-3.2),(x+s*2.2,end+1),(x-s*2,end+1)],-1,12))
    return one(tray)


def gauge():
    """Inert 30 x 44 x 7 insert. Position (15.9, 8.9, 1.6) in tray coordinates."""
    ring=rounded_plate(0,30,0,44,0,7,2).cut(rounded_plate(1.6,28.4,1.6,42.4,-1,8,1))
    return one(ring.fuse(box(1.0,29,21,23,0,7)))

def servo_sizer():
    """One slot at +0.25 mm per side over the proposed 23 x 12.6 SG90 case.
    Two rim marks at the narrow ends distinguish the two clearance axes.
    No pilot spacing is assumed. Match the lugs on a loose servo."""
    p=rounded_plate(-18,18,-10,10,0,2.4,1.6)
    p=p.cut(box(-11.75,11.75,-6.55,6.55,-1,4))
    for side0 in [-1,1]:
        p=p.cut(box(-.35,.35,8*side0-.7,8*side0+.7,1.8,3))
    return one(p)
