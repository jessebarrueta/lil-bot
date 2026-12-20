"""Lil-Bot v1.4 A / mechanical prototype. All dimensions in mm.
Local origin is the rear corner of the lower face on the access side.
Add (-44, -32, 117) to put a closed frame in the v1.3 assembly.
Geometry is authored here. No STEP or mesh input is needed to rebuild.
"""
from dataclasses import dataclass
import cadquery as cq

ORIGIN=(-44.,-32.,117.)
FLOOR=2.4
HEIGHT=13.2
LEFT=9.2                        # X of the inside of the left guide
FIT=.40                         # horizontal nominal clearance on each side
TOOTH=8.0                       # 1.2 engagement against the left guide
PIVOT_Y=30.9
BOLT=[(x,y) for x in (4.5,76.5) for y in (11.,53.)]
HIP=[(x,y) for x in (38.,60.) for y in (10.,54.)]

@dataclass(frozen=True)
class Size:
    coupon: bool
    @property
    def right(self): return 35.8 if self.coupon else 71.8
    @property
    def stop(self): return 43.9 if self.coupon else 59.9
    @property
    def name(self): return 'Test' if self.coupon else 'Full'
    @property
    def grip(self): return (21.8,34.) if self.coupon else (29.,57.)
    @property
    def shift(self): return (0.,0.,0.) if self.coupon else ORIGIN
TEST,FULL=Size(True),Size(False)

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

def frame(size):
    r,end=size.right,size.stop
    part=(rounded_plate(5.4,r+3.8,0,end+2.4,0,HEIGHT,1.4) if size.coupon
          else rounded_plate(0,81,0,64,0,HEIGHT,8.0))
    if not size.coupon:
        # Ø2.2 through, Ø4.2 x 2 counterbores below. Ø4.2 x 90° seats above.
        for x,y in BOLT:
            part=part.cut(cylinder(x,y,1.1,-1,14),cylinder(x,y,2.1,-1,2))
        for x,y in HIP:
            part=part.cut(cylinder(x,y,1.1,-1,1.4),
                          cq.Solid.makeCone(1.1,2.1,1,cq.Vector(x,y,1.4)))
        # Exact rear cable route of the v1.3 cassette, including the vertical exit.
        part=part.cut(box(-1,11,26,38,5,11),box(3.5,7,26,38,5,14))
    # Self-supporting guide roof, 1.6 x 45 degrees. The body closes the open top.
    part=part.cut(profile([(7.6,2.4),(r+1.6,2.4),(r+1.6,3.8),(r,5.4),
                           (r,14),(LEFT,14),(LEFT,5.4),(7.6,3.8)],-1,end))
    # The 0.8 mm funnels at the entrance do not change the fit over the working length.
    for x,sign in ((LEFT,1),(r,-1)):
        part=part.cut(plan([(x-1.8*sign,-1),(x+2*sign,-1),(x+2*sign,.8),(x,.8)],2.4,14))
    # Open-top detent pocket, 0.5 mm lost motion to the front catch face.
    part=part.cut(box(7.05,10.2,3.9,9.0,2.4,14))
    return one(part)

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

def tray(size,fit=FIT):
    r,end=size.right,size.stop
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
                    box(20.4,r-fit,0,4.4,1.6,10.2),
                    box(14.,r-fit,end-1.6,end,1.6,7.6))
    # Fill the blended end of the spring slot to the full hinge height.
    tray=tray.fuse(hook_and_pad(),box(9.6,15.4,PIVOT_Y,33,0,7.6))
    tray=tray.cut(cylinder(12.5,PIVOT_Y,1.3,-1,9))
    # Thumb recess and lip. The 45° return ends in a 0.55 mm fingernail ledge.
    tray=tray.cut(side([(-1,1.0),(1.8,1.0),(2.8,2),(2.8,6.2),
                        (.55,8.45),(-1,8.45)],*size.grip))
    if not size.coupon:
        # A transverse fence leaves a separate 6.1 mm trough at the inner end.
        # A notched crossover is for a FUTURE lead route, no live power contacts.
        tray=tray.fuse(box(15.4,69.8,50.6,52.2,1.6,6.2))
        tray=tray.cut(box(17.4,28,50.4,52.4,2.8,8))
    # Bevel the two leading corners. The end face itself is the hard stop.
    for x,s in ((xl,1),(xr,-1)):
        tray=tray.cut(plan([(x-s*2,end-3.2),(x+s*2.2,end+1),(x-s*2,end+1)],-1,12))
    return one(tray)

def gauge():
    """Light hollow gauge with a center bar for lifting. No functional electronics."""
    rim=rounded_plate(0,52,0,42,0,8,2.5).cut(rounded_plate(1.6,50.4,1.6,40.4,-1,9,1.2))
    return one(rim.fuse(box(25,27,1.,41,0,8)))

def print_parts(size):
    return frame(size),tray(size)

def centered(s,x,y):
    b=s.BoundingBox()
    return s.translate((x-(b.xmax+b.xmin)*.5,y-(b.ymax+b.ymin)*.5,-b.zmin))

def layout(size,parts):
    # Absolute bed placement for a generic 180 x 180 mm bed.
    return ([centered(parts[0],71,90),centered(parts[1],112,90)] if size.coupon else
            [centered(parts[0],90,52),centered(parts[1],90,127)])

if __name__=='__main__':
    for sz in (TEST,FULL):
        f,d=print_parts(sz)
        for a in (f,d):
            b=a.BoundingBox()
            print(sz.name,(b.xlen,b.ylen,b.zlen),a.Volume()/1000,len(a.Solids()),a.isValid())
        print('closed overlap',f.intersect(d.translate((0,0,2.4))).Volume())
