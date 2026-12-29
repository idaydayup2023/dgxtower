// Reversible DGX Tower panel, USB-C always physically downward if desired.
// See official Waveshare ESP32-C6-LCD-1.47 mechanical drawing.
base_file="FrontCassette_Offset9_base.stl"; part="panel";
cx=226; cz=44; face_y=1; pcb_h=36.37; display_offset=1;
end_lo=cz-pcb_h/2-display_offset; end_hi=2*cz-end_lo;
module box(w,y0,y1,h,zc){translate([cx-w/2,y0,zc-h/2])cube([w,y1-y0,h]);}
module rounded_slot(w,h,r,y0,y1){
 hull()for(dx=[-1,1])for(dz=[-1,1])
 translate([cx+dx*(w/2-r),y0,cz+dz*(h/2-r)])
 rotate([-90,0,0])cylinder(h=y1-y0,r=r,$fn=256);
}
module front_window(){rounded_slot(17.3892,32.352,2.30,-0.05,face_y+0.05);}
module rear_pocket(){
 box(21.0,face_y,6.05,39.0,cz);
 for(z=[end_lo+7.04,2*cz-(end_lo+7.04)])box(23.6,face_y,6.05,7.0,z);
 for(s=[-1,1])translate([cx-7,face_y, s==-1? end_lo-17 : end_hi-0.5])cube([14,5.05,17.5]);
}
module clip_profile(xmid,w,pts){multmatrix([[0,0,1,xmid-w/2],[1,0,0,0],[0,1,0,0],[0,0,0,1]])linear_extrude(height=w)polygon(pts);}
module spring_lower(xmid){
 // Symmetric long cantilevers; toe reaches corners in either USB orientation.
 clip_profile(xmid,2.8,[[5.4,end_lo-11.5],[5.4,end_lo-8.5],[6.9,end_lo-7.6],[6.9,end_lo-0.45],[6.5,end_lo+2.75],[7.6,end_lo+2.75],[8.25,end_lo-0.5],[8.25,end_lo-10.5],[7.5,end_lo-11.5]]);
}
module panel(){
 union(){
 difference(){import(base_file,convexity=10);front_window();rear_pocket();}
 for(x=[cx-8.4,cx+8.4]){spring_lower(x);translate([0,0,2*cz])mirror([0,0,1])spring_lower(x);}
 }
}
// Place 2mm shim at non-USB end to center active LCD; remove and move to opposite end when reversing board.
module shim(){cube([20.6,4.5,2.0]);}

// V5: ONE removable back insert, same symmetrical location for USB-up and USB-down module.
plate_y0=8.90; plate_y1=11.30; plate_half=9.15;
module guide_one(zc,sign){
 translate([cx,0,0])scale([sign,1,1])translate([-cx,0,0])
 difference(){
 union(){
  translate([cx+9.4,5.4,zc-2.6])cube([1.0,7.3,5.2]);
  translate([cx+7.9,8.0,zc-2.6])cube([2.5,0.7,5.2]);
  translate([cx+7.9,11.6,zc-2.6])cube([2.5,1.1,5.2]);
 }
 // Detent receiving notch on inner face, does not cut through outer wall.
 translate([cx+9.37,8.85,zc-1.0])cube([0.50,2.6,2.0]);
 }
}
module guides(){for(z=[18,70])for(s=[-1,1])guide_one(z,s);}
module ramp_bump(zc,sgn){
 translate([cx,0,0])scale([sgn,1,1])translate([-cx,0,0])
 multmatrix([[1,0,0,0],[0,0,1,plate_y0+0.15],[0,1,0,0],[0,0,0,1]])
 linear_extrude(height=plate_y1-plate_y0-0.30)
 polygon([[cx+plate_half-0.05,zc-1.2],[cx+9.6,zc-0.3],[cx+9.6,zc+0.3],[cx+plate_half-0.05,zc+1.2]]);
}
module back_insert(){
 union(){
  for(s=[-1,1])translate([cx+s*8.075-1.075,plate_y0,14])cube([2.15,plate_y1-plate_y0,60]);
  // Central bridge, above the 7.6mm component envelope. SD/USB regions remain open.
  translate([cx-plate_half,9.20,39])cube([2*plate_half,plate_y1-9.20,10]);
  // Small symmetric self-retaining bumps; no separate loose pins.
  for(z=[18,70])for(s=[-1,1])ramp_bump(z,s);
 }
}
module all_panel(){union(){panel();guides();}}
module assembly(){all_panel();back_insert();}
if(part=="shim")shim();else if(part=="insert")back_insert();else if(part=="assembly")assembly();else if(part=="interference")intersection(){all_panel();back_insert();}else all_panel();
