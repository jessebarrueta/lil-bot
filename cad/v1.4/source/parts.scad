// Radio / 02. Coordinates in mm, +X looks through the display, +Y faces the hero camera.
// Inputs are solids separated from the verified Radio 02 assets by build.py.
// 'which' and 'side' are provided by build.py. The project does not require a STEP conversion.
$fn=48;
module part(name) { import(str("../work/parts/",name,".stl"),convexity=10); }
module box(x0,x1,y0,y1,z0,z1) {translate([x0,y0,z0])cube([x1-x0,y1-y0,z1-z0]);}
module hole(x,y,z0,z1,r){translate([x,y,z0])cylinder(h=z1-z0,r=r);}
module pair(){children();mirror([0,1,0])children();}
module handed(s){ if(s=="L") children(); else mirror([0,1,0])children(); }
module rail_sweep(){
  translate([0,23.2,80.6]) rotate([90,0,0]) linear_extrude(70)
    polygon([[-21.2,0],[21.2,0],[21.2,1.4],[19.6,3],[19.6,8],[-19.6,8],[-21.2,1.4]]);
}
module cutouts(){
  rail_sweep();
  box(-21.75,-18.6,-28.9,-23.8,80.6,88.1); // left catch
  box(-21.37,21.37,-41,-32,80.6,88.1);
}
module tub(){
  difference(){
    union(){
      part("torso_charcoal_0");
      box(-22.8,22.8,-30.7,25.2,80.35,86.8); // two captured runners and backstop
    }
    cutouts();
    // Side channels outside the travel corridor. Route toward the rear end of the electronics deck.
    pair()box(-26.6,-23.5,8.5,18,76,82);
  }
}
module body(){
  difference(){
    part("torso_cream_0");
    // 3 mm service opening below the lowest groove on the far side only.
    box(-21.35,21.35,-42,-17,86,90);
  }
}
module dock(){
  // Actual tub cross-section on a shortened, level footing. No motor cradles.
  intersection(){ tub(); box(-29.1,29.1,-40,27.5,78,88); }
}
module bridge(){
  // Keep the access port and screw lands. Fill the first external groove on this test only
  // so the cut plane can sit flat with no cantilever. The body retains all nine grooves.
  union(){
    intersection(){body();box(-29.1,29.1,-35,-21.8,86.9,93.2);}
    box(-28.35,28.35,-33,-29.6,90.67,92.4);
  }
}
module visor(){
  // Clear the corner radii of the front window. Leave the front profile intact.
  intersection(){part("torso_charcoal_2");
    hull(){for(y=[-17.7,17.7], z=[101.5,112.5])
      translate([29,y,z])rotate([0,90,0])cylinder(h=8,r=5.15);}}
}
module deck(){
  difference(){
    intersection(){part("torso_charcoal_1");box(-31,23,-26.8,26.8,93,99);}
    pair()hole(-26,25,92,99,3.35);
  }
}
module leg(s){
  // Rigid ankle. Union the modeled gusset and shin and remove hidden material in the sole.
  // Pilot holes point up from the two recessed screw seats in the rocker.
  difference(){
    union(){
      intersection(){
        union(){part(str("shin_",s,"_0"));part(str("shin_",s,"_1"));}
        box(-25,20,-45,45,7.5,50);
      }
      handed(s)box(-2.5,8.5,25.75,34.75,5.7,9.8);
      handed(s)translate([3,24.4,13.5])rotate([-90,0,0])cylinder(r=1.8,h=11.8);
    }
    handed(s)for(x=[-0.25,6.25])hole(x,30.25,5,11.2,.90);
    // Recess around the simulated 5.2 mm output boss. Preserve the center screw bore.
    handed(s)translate([-13.8,31.65,37.5])rotate([-90,0,0])cylinder(r=2.92,h=2);
  }
}
module foot(s){
  difference(){
    part(str("foot_",s,"_0"));
    handed(s)box(-2.8,8.8,25.45,35.05,5.45,9);
    handed(s)for(x=[-0.25,6.25]){
      hole(x,30.25,-2,8,1.15);
      hole(x,30.25,-2,2.35,2.25);
    }
  }
}
module hip(s){
  difference(){
    part(str("hip_",s,"_0"));
    handed(s){
      translate([4,31.65,65.5])rotate([-90,0,0])cylinder(r=2.92,h=2);
      translate([14.8,17.5,65.5])rotate([0,90,0])cylinder(r=2.92,h=1.55);
    }
  }
}
// Clean up the faceted screw bores only on the actual base. Bench test is hardware free.
if(which=="base")difference(){
  tub();
  for(x=[-26,26],y=[-25,25]) hole(x,y,75,89,1.24);
}
if(which=="socket")intersection(){ foot("L"); box(-7.5,13.5,20.5,40,3.3,8.2); }
if(which=="key")intersection(){ leg("L"); box(-9.1,15,19.5,41,4,9.5); }
if(which=="shell")body();
if(which=="dock")dock();
if(which=="bridge")bridge();
if(which=="visor")visor();
if(which=="deck")deck();
if(which=="leg")leg(side);
if(which=="foot")foot(side);
if(which=="hip")hip(side);
