// DGX Tower 9 mm offset / Waveshare ESP32-C6-LCD-1.47 rear mount, prototype
// x lateral, y depth (rear +), z vertical. User-supplied 220mm opening centered, x17..237.
// Official board 20.32 x36.37, glass 19.39x36.28, AA 17.39x32.35, envelope 7.60.
cx=226; screen_z=44; pcb_z=43; pcb_h=36.37; pcb_lo=pcb_z-pcb_h/2; pcb_hi=pcb_z+pcb_h/2;
face_y=1.0; eps=0.02;
module box(w,y0,y1,h,zc) {translate([cx-w/2,y0,zc-h/2])cube([w,y1-y0,h]);}
module clip_profile(xmid,w,pts){multmatrix([[0,0,1,xmid-w/2],[1,0,0,0],[0,1,0,0],[0,0,0,1]])linear_extrude(height=w)polygon(pts);}
module front_window(){
 hull(){box(18.3,-0.05,0.02,33.3,screen_z);box(17.8,face_y-0.02,face_y+0.05,32.8,screen_z);}
}
module rear_pocket(){
 box(21.0,face_y,6.05,37.0,pcb_z);
 // The recess is open towards rear; local button clearances only, within panel thickness.
 box(23.6,face_y,6.05,7.0,pcb_lo+7.04);
 // USB cable slot, behind fascia only: at least 14mm connector width, extends 17 mm below PCB.
 translate([cx-7,face_y,pcb_lo-17])cube([14,5.05,17.5]);
}
module top_hook(xmid){
 // Two rigid corner hooks; fit the top of the PCB first, catch on PCB/acrylic edge, not LCD.
 clip_profile(xmid,3.4,[[5.4,pcb_hi+0.32],[5.4,pcb_hi+3.2],[8.3,pcb_hi+3.2],[8.3,pcb_hi+0.3],[7.6,pcb_hi-0.75],[6.5,pcb_hi-0.75],[6.5,pcb_hi+0.32]]);
}
module bottom_spring(xmid){
 // Retaining fingers are long in z, deflect towards rear for removal; independent USB corridor.
 clip_profile(xmid,2.8,[[5.4,pcb_lo-11.5],[5.4,pcb_lo-8.5],[6.9,pcb_lo-7.6],[6.9,pcb_lo-0.45],[6.5,pcb_lo+0.75],[7.6,pcb_lo+0.75],[8.25,pcb_lo-0.5],[8.25,pcb_lo-10.5],[7.5,pcb_lo-11.5]]);
}
union(){
 difference(){import("OPTIONAL_Front_Plate_FrontCassette_Filter_Offset9mm_Left.stl",convexity=10);front_window();rear_pocket();}
 for(x=[cx-8.4,cx+8.4]){top_hook(x);bottom_spring(x);}
}
