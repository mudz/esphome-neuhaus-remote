// Case for the Neuhaus lamp transmitter: ESP32-C6-DevKitC-1 + CC2500 S075 (SMA antenna).
// Both boards lie chip side DOWN, Dupont plugs and wires point up to the lid.
// Hangs on two screws (keyholes in the floor) with the antenna up and the USB cable down, or lies flat.
$fn = 48;
part = "print"; // [print, box, lid, assembly, exploded, clash, fit]

/* [Measured on the real boards] */
c6_h = 22.45;     // C6: chip side to end of the plugs
s_len = 30.1;     // S075 board
s_wid = 18.3;
sma_sq = 1.4;     // square part of the socket
sma_thread = 8;
s_h = 20;

/* [C6, Espressif drawing v1.2] */
c6_len = 51.8;
c6_ant = 6.35;
c6_wid = 25.4;
usb_y = 19.9;     // centre of the socket labelled USB, board chip side down
usb_z = 3.2;      // socket height above the board = lowest point (typical value)

/* [Case] */
wall = 2;
wire = 8;         // bend space above the plugs
pad = 2.5;        // C6 rests this high, so the USB opening stays above the floor
gap = 0.4;        // around the boards
usb_open = [13, 7.5];
sma_hole = 7;
sma_z = 9;        // antenna axis above the inner floor
lid_gap = 0.2;
pcb = 1.6;

L = c6_len + c6_ant + 3.5;
H = pad + c6_h + wire;
c6_x = 0.3;  c6_y = gap;
rib = 1.6;
s_y = c6_y + c6_wid + gap + rib + 3 + rib + gap;
W = s_y + s_wid + gap;
s_x = L - sma_sq - 0.2 - s_len;      // header end of the S075
s_zc = sma_z - pcb/2;                // chip side of the S075 (assumes the socket is centred on the board)
c6_back = pad + usb_z + pcb;         // C6 side the plugs are on
key_y = s_y + s_wid/2;
key_x = [8, L - 21];

module rbox(l, w, h, r) { linear_extrude(h) offset(r) offset(-r) square([l, w]); }

// screw head pocket: closed towards the electronics
module key_cap(x) translate([x, key_y, 0]) linear_extrude(4) offset(1.4) hull() { circle(d=8); translate([6, 0]) circle(d=8); }
module key_cut(x) translate([x, key_y, 0]) {
  translate([0, 0, -wall-1]) cylinder(d=8, h=wall+1+2.8);
  translate([0, 0, -wall-1]) linear_extrude(wall+1.01) hull() { circle(d=3.8); translate([6, 0]) circle(d=3.8); }
  linear_extrude(2.8) hull() { circle(d=8); translate([6, 0]) circle(d=8); }
}
module slots(n, x0, y) for (i=[0:n-1]) translate([x0 + i*5, y, 14]) cube([2, 3*wall, 12]);

module box() difference() {
  union() {
    difference() {
      translate([-wall, -wall, -wall]) rbox(L+2*wall, W+2*wall, H+wall, 3);
      rbox(L, W, H+1, 1);
    }
    // C6: pads under the USB sockets and the metal shield
    translate([0, 0, -0.01]) cube([6, c6_y+c6_wid, pad]);
    translate([c6_x + 36, c6_y + c6_wid/2 - 6, -0.01]) cube([12, 12, pad]);
    for (x=[6, 40]) translate([x, c6_y+c6_wid+gap, -0.01]) cube([9, rib, c6_back+1]);           // side
    translate([c6_x+c6_len+c6_ant+gap, c6_y+c6_wid/2-5, -0.01]) cube([rib, 10, c6_back]);        // end stop
    // S075: ledges along both long edges, side guide, stop behind the header end
    for (y=[s_y-gap-rib, s_y+s_wid-1.5]) translate([s_x+10, y, -0.01]) cube([11, y<s_y ? gap+rib+1.5 : 1.5+gap+0.1, s_zc]);
    translate([s_x+10, s_y-gap-rib, -0.01]) cube([11, rib, s_zc+pcb+1]);
    translate([s_x-gap-rib, s_y+3, -0.01]) cube([rib, s_wid-6, s_zc+pcb]);
    for (x=key_x) key_cap(x);
  }
  translate([-wall-1, c6_y+usb_y-usb_open[0]/2, pad+usb_z/2-usb_open[1]/2]) rotate([90, 0, 90])
    linear_extrude(wall+1) offset(1.5) offset(-1.5) square(usb_open);
  translate([L-0.5, s_y+s_wid/2, sma_z]) rotate([0, 90, 0]) hull() for (d=[-0.6, 0.6]) translate([d, 0, 0]) cylinder(d=sma_hole, h=wall+2);
  for (x=key_x) key_cut(x);
  slots(9, 9, -2*wall);
  slots(9, 9, W-wall);
  // grooves for the lid's snap ridges
  for (y=[0, W]) translate([L/2-12, y, H-3]) rotate([0, 90, 0]) cylinder(d=1.4, h=24, $fn=4);
  translate([L-0.5, 14, H-1.2]) cube([wall+1, 10, 2]);   // screwdriver notch
}

// lid in its closed position
module lid() {
  translate([-wall, -wall, H]) rbox(L+2*wall, W+2*wall, wall, 3);
  difference() {
    translate([lid_gap, lid_gap, H-5]) rbox(L-2*lid_gap, W-2*lid_gap, 5.01, 1);
    translate([1.6, 1.6, H-6]) rbox(L-3.2, W-3.2, 7, 1);
  }
  for (y=[lid_gap, W-lid_gap]) translate([L/2-11, y, H-3]) rotate([0, 90, 0]) cylinder(d=1.0, h=22, $fn=4);
  // posts that keep the boards from lifting, between the plugs
  translate([c6_x+20, c6_y+c6_wid/2, c6_back+0.3]) cylinder(d=7, h=H-c6_back);
  translate([s_x+18, s_y+s_wid/2, s_zc+pcb+0.3]) cylinder(d=6, h=H-s_zc-pcb);
}

// simplified boards for checking
module boards() {
  translate([c6_x, c6_y, pad]) {
    translate([0, 0, usb_z]) cube([c6_len, c6_wid, pcb]);
    for (y=[usb_y, c6_wid-usb_y]) translate([0, y-4.5, 0]) cube([7.3, 9, usb_z]);
    translate([c6_len+c6_ant-25.5, c6_wid/2-9, usb_z-0.8]) cube([25.5, 18, 0.8]);
    translate([c6_len+c6_ant-25.5, c6_wid/2-8, 0.1]) cube([18.5, 16, usb_z-0.1]);
    for (y=[0, c6_wid-2.54]) translate([10.9, y, usb_z-1.5]) cube([40.6, 2.54, c6_h-usb_z+1.5]);
  }
  translate([s_x, s_y, s_zc]) {
    cube([s_len, s_wid, pcb]);
    translate([5.5, 2, -1.5]) cube([20, s_wid-4, 1.5]);
    translate([0.2, 1.5, -1.5]) cube([5.1, s_wid-3, 1.5+s_h-3.25+0.8]);
    translate([s_len, s_wid/2-3.25, pcb/2-3.25]) cube([sma_sq, 6.5, 6.5]);
    translate([s_len+sma_sq, s_wid/2, pcb/2]) rotate([0, 90, 0]) cylinder(d=6.35, h=sma_thread);
  }
  // USB-C plug, largest plastic part the standard allows
  translate([-25, c6_y+usb_y-6.2, pad+usb_z/2-3.25]) cube([25, 12.4, 6.5]);
}

if (part == "box") box();
if (part == "lid") translate([0, W, H+wall]) rotate([180, 0, 0]) lid();
if (part == "print") { translate([0, 0, wall]) box(); translate([0, 2*W+12, H+wall]) rotate([180, 0, 0]) lid(); }
if (part == "assembly") { color("white") box(); color("green") boards(); }
if (part == "exploded") { color("white") box(); color("seagreen") boards(); color("lightsteelblue") translate([0, 0, 38]) lid(); }
if (part == "clash") { intersection() { union() { box(); lid(); } boards(); } }
if (part == "fit") intersection() { box(); lid(); }
echo(outer=[L+2*wall, W+2*wall, H+2*wall]);
