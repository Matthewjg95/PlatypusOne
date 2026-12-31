// PlatypusOne demo enclosure, 5" (Waveshare 5-DSI-TOUCH-A), 2026-12-04
//
// Demo scope: UNO Q + UNO Media Carrier, 5" DSI panel, IMX219 CSI camera,
// VL53L8CX ToF, BMI270 if it works. No battery, no trigger (touch CAPTURE).
// The UGREEN hub rides outside, strapped to the back through two slots.
//
// Three parts, all flat, no supports, sized for the Ender 3 V2 (220 x 220):
//   shell     tub, floor down. UNO Q pins, display ledges, bezel bosses,
//             USB-C window for the hub cable, vents, strap slots.
//   bezel     front plate, face down. Display window; the lip on its
//             underside locates it inside the shell walls.
//   head      sensor bulkhead = the top edge ("barrel"). Camera + ToF look
//             out through it. Slides into grooves in the shell's side walls,
//             trapped by the bezel. Small, so it is the part to iterate.
//
//   openscad -D 'PART="shell"' -o shell.stl platypusone_demo.scad
//   PART = shell | bezel | head | assembly | template
//
// Frame: front view (looking at the screen), x across, y up toward the
// barrel, z out of the back floor toward the screen. Lengths in mm.
//
// Dimension status: VENDOR = datasheet, MATTHEW = taken from his 5" shell
// (CAD/5inEnclosureProto.stl), ASSUMED = guess, MEASURE before printing the
// shell (the head and bezel are cheap to reprint).

PART = "assembly";

$fn = 40;
E = 0.01;

// --- shell -----------------------------------------------------------------
WALL = 2.0;
FLOOR = 1.6;
H_SHELL = 27.0;  // MATTHEW: his shell depth; set by the UNO Q + carrier stack. MEASURE
R_BOT = 8.0;  // bottom corners (in the hand)
R_TOP = 2.0;  // barrel corners, nearly square so the head sits flush
IN_W = 77.1;  // MATTHEW
CHIN = 8.0;  // below the display: bottom bezel screws

// --- display: Waveshare 5-DSI-TOUCH-A -----------------------------------------
DISP_W = 72.8;  // VENDOR outline
DISP_L = 129.0;  // VENDOR outline
DISP_T = 10.6;  // VENDOR, glass to the tallest feature on the back
DISP_CLR = 0.5;
LIP_SIDE = 2.5;  // bezel overlap on the glass, long sides
LIP_END = 3.0;  // bezel overlap on the glass, ends (FPC end unknown: ASSUMED)
LEDGE_W = 1.5;  // support posts along the long sides, this far under the panel's edge
LEDGE_N = 4;  // per side
LEDGE_LEN = 8.0;

// --- UNO Q + Media Carrier (board flipped, as in Matthew's shell) ---------------
UNO_L = 68.58;  // VENDOR
UNO_W = 53.34;  // VENDOR
UNO_HOLES = [[13.97, 2.54], [15.24, 50.8], [66.04, 7.62], [66.04, 35.56]];  // VENDOR (UNO)
STANDOFF_H = 11.0;  // MATTHEW
STANDOFF_D = 6.0;
PIN_D = 2.8;  // MATTHEW: locating pins into the 3.2 holes
PIN_H = 3.0;
UNO_GAP = 1.0;  // display pocket to board edge
USB_UNO_Y = 37.8;  // MATTHEW: USB-C centre along the board's 53.34 edge
USB_W = 12.0;  // MATTHEW
USB_H = 10.5;  // MATTHEW
USB_DROP = 2.5;  // MATTHEW: centre below the standoff top (flipped board)

// --- sensor head ---------------------------------------------------------------
CAM_ZONE = 12.0;  // behind the head: camera board, FFC, ToF wiring. ASSUMED
HEAD_T = 3.0;
GROOVE = 1.0;  // into each side wall
HEAD_CLR = 0.3;
CAM_BOARD = [25.0, 23.86];  // ASSUMED Pi camera v2 class (B0394): x, z
CAM_HOLES = [21.0, 12.5];  // ASSUMED, holes 2.0 from the side and top edges
CAM_LENS_FROM_TOP = 9.46;  // ASSUMED
CAM_WIN = 10.0;  // lens holder window, generous
CAM_X = 30.0;  // camera centre from the inner left wall
TOF_BOARD = [12.7, 22.9];  // repo: Pololu carrier, x, z
TOF_WIN = [12.0, 14.0];  // generous: sensor position on the carrier ASSUMED
TOF_X = 54.0;  // ToF centre from the inner left wall

// --- bezel ---------------------------------------------------------------------
T_BEZ = 2.4;
LIP_T = 1.2;
LIP_H = 2.0;
FIT = 0.3;
SCREW_CLR = 3.4;  // M3
SCREW_HEAD = 6.2;
SCREW_CB = 1.2;  // counterbore depth
BOSS_D = 7.0;
PILOT = 2.6;  // M3 self-tapping into PLA
LABEL = "PLATYPUS ONE";

// --- back ----------------------------------------------------------------------
STRAP = [24.0, 3.5];  // hub strap slots (20 mm hook-and-loop strap)
STRAP_Y = [30.0, 110.0];
VENT = [36.0, 2.5];
VENT_N = 7;

// --- derived -------------------------------------------------------------------
W = IN_W + 2 * WALL;
X0 = WALL;
POCKET_W = DISP_W + 2 * DISP_CLR;
POCKET_L = DISP_L + 2 * DISP_CLR;
POCKET_X0 = X0 + (IN_W - POCKET_W) / 2;
POCKET_Y0 = WALL + CHIN;
POCKET_Y1 = POCKET_Y0 + POCKET_L;
UNO_Y0 = POCKET_Y1 + UNO_GAP;  // board edge toward the display
UNO_Y1 = UNO_Y0 + UNO_W;  // board edge toward the head
UNO_X0 = X0 + 0.2;  // USB end against the left wall
HEAD_Y0 = UNO_Y1 + CAM_ZONE;  // inner face of the head
L = HEAD_Y0 + HEAD_T + GROOVE;  // a 1 mm wall lip outside the head
Z_TOP = FLOOR + STANDOFF_H;  // standoff tops
Z_LEDGE = H_SHELL - DISP_T;
IN_H = H_SHELL - FLOOR;
BOSSES = [
  [X0 + 6.5, WALL + CHIN / 2 + 0.5], [W - X0 - 6.5, WALL + CHIN / 2 + 0.5],
  [X0 + 4.5, HEAD_Y0 - 5.0], [W - X0 - 4.5, HEAD_Y0 - 5.0],
];

function uno_xy(p) = [UNO_X0 + p[0], UNO_Y1 - p[1]];  // flipped (mirrored) board

echo(str("outline ", W, " x ", L, " x ", H_SHELL + T_BEZ, " mm"));
echo(str("display pocket y ", POCKET_Y0, "..", POCKET_Y1, ", UNO y ", UNO_Y0, "..", UNO_Y1, ", head ", HEAD_Y0));
assert(L <= 215, "longer than the Ender bed allows with margin");
assert(CAM_BOARD[1] <= IN_H - 1, "camera board taller than the shell interior");

// --- helpers -------------------------------------------------------------------
module outline2d(inset = 0) {
  // rounded bottom corners, nearly square barrel corners
  rb = max(R_BOT - inset, 0.5);
  rt = max(R_TOP - inset, 0.3);
  hull() {
    for (x = [inset + rb, W - inset - rb]) translate([x, inset + rb]) circle(r = rb);
    for (x = [inset + rt, W - inset - rt]) translate([x, L - inset - rt]) circle(r = rt);
  }
}

module rbox(size, r = 1) {
  // rounded-corner extrusion, origin at the corner
  translate([r, r, 0]) linear_extrude(size[2]) offset(r = r) square([size[0] - 2 * r, size[1] - 2 * r]);
}

// --- shell ---------------------------------------------------------------------
module shell() {
  difference() {
    union() {
      difference() {
        linear_extrude(H_SHELL) outline2d();
        translate([0, 0, FLOOR]) linear_extrude(H_SHELL) outline2d(WALL);
      }
      // UNO Q standoffs + pins
      for (h = UNO_HOLES) translate(uno_xy(h)) {
        cylinder(d = STANDOFF_D, h = Z_TOP);
        cylinder(d = PIN_D, h = Z_TOP + PIN_H);
      }
      // display support posts under the long edges of the panel
      // (from the wall to LEDGE_W under the panel's edge)
      for (x = [X0 - E, POCKET_X0 + POCKET_W - DISP_CLR - LEDGE_W])
        for (i = [0 : LEDGE_N - 1])
          translate([x, POCKET_Y0 + 6 + i * (POCKET_L - 12 - LEDGE_LEN) / (LEDGE_N - 1), 0])
            cube([POCKET_X0 + DISP_CLR + LEDGE_W - X0 + E, LEDGE_LEN, Z_LEDGE]);
      // bezel bosses, merged into the walls
      for (b = BOSSES) translate([b[0], b[1], 0]) cylinder(d = BOSS_D, h = H_SHELL);
    }
    // pilot holes
    for (b = BOSSES) translate([b[0], b[1], FLOOR + 1]) cylinder(d = PILOT, h = H_SHELL);
    // head: open barrel end + grooves in both side walls
    translate([X0, HEAD_Y0 + HEAD_T - E, FLOOR]) cube([IN_W, GROOVE + 2 * E, H_SHELL]);
    translate([X0 - GROOVE, HEAD_Y0 - HEAD_CLR, FLOOR - 0.6])
      cube([IN_W + 2 * GROOVE, HEAD_T + 2 * HEAD_CLR, H_SHELL]);
    // USB-C window, left wall, for the hub cable into the UNO Q
    translate([-E, uno_xy([0, USB_UNO_Y])[1] - USB_W / 2, Z_TOP - USB_DROP - USB_H / 2])
      cube([WALL + 2 * E, USB_W, USB_H]);
    // vents under the board (SoC faces the floor on the flipped board)
    for (i = [0 : VENT_N - 1])
      translate([X0 + 21, UNO_Y0 + 6 + i * (UNO_W - 12 - VENT[1]) / (VENT_N - 1), -E])
        rbox([VENT[0], VENT[1], FLOOR + 2 * E], 1.2);
    // hub strap slots
    for (y = STRAP_Y)
      translate([W / 2 - STRAP[0] / 2, POCKET_Y0 + y, -E]) rbox([STRAP[0], STRAP[1], FLOOR + 2 * E], 1.5);
  }
}

// --- bezel ---------------------------------------------------------------------
module bezel_2d_window() {
  translate([POCKET_X0 + DISP_CLR + LIP_SIDE, POCKET_Y0 + DISP_CLR + LIP_END])
    offset(r = 1.5) offset(delta = -1.5) square([DISP_W - 2 * LIP_SIDE, DISP_L - 2 * LIP_END]);
}

// Modelled in place (sits on the shell rim); printed face down.
module bezel() {
  difference() {
    union() {
      translate([0, 0, H_SHELL]) linear_extrude(T_BEZ) outline2d();
      // locating lip inside the walls; stops short of the head groove
      translate([0, 0, H_SHELL - LIP_H]) linear_extrude(LIP_H + E) difference() {
        intersection() {
          outline2d(WALL + FIT);
          square([W, HEAD_Y0 - HEAD_CLR - 0.5]);
        }
        outline2d(WALL + FIT + LIP_T);
        for (b = BOSSES) translate(b) circle(d = BOSS_D + 1.0);
      }
    }
    // display window with a 45 degree chamfer to the face, so touches reach the edges
    translate([0, 0, H_SHELL - LIP_H - E]) linear_extrude(LIP_H + T_BEZ / 2 + E) bezel_2d_window();
    translate([0, 0, H_SHELL + T_BEZ / 2]) minkowski_free_chamfer(T_BEZ / 2 + E);
    // pocket in the lip for the glass
    translate([POCKET_X0, POCKET_Y0, H_SHELL - LIP_H - E]) cube([POCKET_W, POCKET_L, LIP_H + E]);
    // screws: clearance + counterbore
    for (b = BOSSES) translate([b[0], b[1], 0]) {
      cylinder(d = SCREW_CLR, h = 100);
      translate([0, 0, H_SHELL + T_BEZ - SCREW_CB]) cylinder(d = SCREW_HEAD, h = 10);
    }
    // label in the chin, engraved 0.6
    translate([W / 2, WALL + CHIN / 2 + 0.5, H_SHELL + T_BEZ - 0.6])
      linear_extrude(1) text(LABEL, size = 3.2, halign = "center", valign = "center", font = "Liberation Sans:style=Bold");
  }
}

module minkowski_free_chamfer(h) {
  // window grown outward by h over height h (a 45 degree flare)
  hull() {
    linear_extrude(E) bezel_2d_window();
    translate([0, 0, h]) linear_extrude(E) offset(delta = h) bezel_2d_window();
  }
}

// --- sensor head ---------------------------------------------------------------
// Local frame: x across (0 = inner left wall), z up from the floor, the
// plate's outer face at y = 0 and its inner face at y = HEAD_T. Placed in
// the assembly at the groove.
HEAD_W = IN_W + 2 * GROOVE - 2 * HEAD_CLR;
HEAD_H = IN_H + 0.6 - 0.3;  // drops into the groove's 0.6 recess in the floor

cam_z_top = (IN_H + CAM_BOARD[1]) / 2;  // board top edge (toward the screen), centred
cam_lens_z = cam_z_top - CAM_LENS_FROM_TOP;
tof_z = IN_H / 2;

module head() {
  difference() {
    union() {
      translate([-GROOVE + HEAD_CLR, 0, -0.6]) cube([HEAD_W, HEAD_T, HEAD_H]);
      // 1 mm stand-offs under the camera's screw holes (clears its front parts)
      for (sx = [-1, 1], z = [cam_z_top - 2.0, cam_z_top - 2.0 - CAM_HOLES[1]])
        translate([CAM_X + sx * CAM_HOLES[0] / 2, HEAD_T - E, z]) rotate([-90, 0, 0]) cylinder(d = 4.0, h = 1.0 + E);
    }
    // camera lens window
    translate([CAM_X - CAM_WIN / 2, -E, cam_lens_z - CAM_WIN / 2]) cube([CAM_WIN, HEAD_T + 2, CAM_WIN]);
    // camera M2 pilots (self-tapping, from inside)
    for (sx = [-1, 1], z = [cam_z_top - 2.0, cam_z_top - 2.0 - CAM_HOLES[1]])
      translate([CAM_X + sx * CAM_HOLES[0] / 2, 0.8, z]) rotate([-90, 0, 0]) cylinder(d = 1.7, h = 10);
    // ToF: locating pocket for the carrier on the inside, window flared outward
    translate([TOF_X - (TOF_BOARD[0] + 0.6) / 2, HEAD_T - 1.0, tof_z - (TOF_BOARD[1] + 0.6) / 2])
      cube([TOF_BOARD[0] + 0.6, 1.0 + E, TOF_BOARD[1] + 0.6]);
    hull() {
      translate([TOF_X - TOF_WIN[0] / 2, HEAD_T - 1.0, tof_z - TOF_WIN[1] / 2]) cube([TOF_WIN[0], E, TOF_WIN[1]]);
      translate([TOF_X - TOF_WIN[0] / 2 - 2, -E, tof_z - TOF_WIN[1] / 2 - 2]) cube([TOF_WIN[0] + 4, E, TOF_WIN[1] + 4]);
    }
    // marks on the inside: camera board outline, ToF "UP"
    translate([CAM_X - CAM_BOARD[0] / 2, HEAD_T - 0.4, cam_z_top - CAM_BOARD[1]])
      difference() {
        cube([CAM_BOARD[0], 1, CAM_BOARD[1]]);
        translate([0.5, -1, 0.5]) cube([CAM_BOARD[0] - 1, 3, CAM_BOARD[1] - 1]);
      }
  }
}

module head_placed() {
  translate([X0, HEAD_Y0 + HEAD_T, FLOOR]) mirror([0, 1, 0]) head();
}

// --- stand-ins for the assembly view ------------------------------------------
module standins() {
  color("black", 0.9) translate([POCKET_X0 + DISP_CLR, POCKET_Y0 + DISP_CLR, Z_LEDGE]) cube([DISP_W, DISP_L, DISP_T]);
  color("teal", 0.8) translate([UNO_X0, UNO_Y0, Z_TOP]) cube([UNO_L, UNO_W, 1.6]);
  color("royalblue", 0.6) translate([UNO_X0, UNO_Y0, Z_TOP + 1.6]) cube([UNO_L, UNO_W, H_SHELL - Z_TOP - 2.0]);
  color("green") translate([X0 + CAM_X - CAM_BOARD[0] / 2, HEAD_Y0 - 1.0 - 1.0, FLOOR + cam_z_top - CAM_BOARD[1]])
    cube([CAM_BOARD[0], 1.0, CAM_BOARD[1]]);
  color("purple") translate([X0 + TOF_X - TOF_BOARD[0] / 2, HEAD_Y0 - 0.6, FLOOR + tof_z - TOF_BOARD[1] / 2])
    cube([TOF_BOARD[0], 1.0, TOF_BOARD[1]]);
}

// --- 1:1 paper template (print at 100 %): lay the real parts on it --------------
module template() {
  difference() {
    outline2d();
    outline2d(0.4);
  }
  difference() {
    outline2d(WALL);
    outline2d(WALL + 0.3);
  }
  // display outline + bezel window
  translate([POCKET_X0 + DISP_CLR, POCKET_Y0 + DISP_CLR]) difference() {
    square([DISP_W, DISP_L]);
    translate([0.3, 0.3]) square([DISP_W - 0.6, DISP_L - 0.6]);
  }
  difference() {
    offset(delta = 0.3) bezel_2d_window();
    bezel_2d_window();
  }
  // UNO Q outline + holes (flipped board: holes as seen from the front)
  translate([UNO_X0, UNO_Y0]) difference() {
    square([UNO_L, UNO_W]);
    translate([0.3, 0.3]) square([UNO_L - 0.6, UNO_W - 0.6]);
  }
  for (h = UNO_HOLES) translate(uno_xy(h)) difference() {
    circle(d = 3.2);
    circle(d = 2.6);
  }
  // bosses
  for (b = BOSSES) translate(b) difference() {
    circle(d = BOSS_D);
    circle(d = BOSS_D - 0.6);
  }
  // head inner face line, camera and ToF positions (edge-on)
  translate([X0, HEAD_Y0]) square([IN_W, 0.3]);
  translate([X0 + CAM_X - CAM_BOARD[0] / 2, HEAD_Y0 - 2.0]) square([CAM_BOARD[0], 0.6]);
  translate([X0 + TOF_X - TOF_BOARD[0] / 2, HEAD_Y0 - 1.0]) square([TOF_BOARD[0], 0.6]);
  // USB window on the left wall
  translate([-3, uno_xy([0, USB_UNO_Y])[1] - USB_W / 2]) square([3, USB_W]);
  // 50 mm scale bar: check the print is 100 %
  translate([W + 6, 10]) square([0.8, 50]);
  translate([W + 4, 10]) square([4.8, 0.6]);
  translate([W + 4, 59.4]) square([4.8, 0.6]);
  translate([W + 9, 35]) rotate(90) text("50 mm", size = 3, halign = "center");
}

// --- output --------------------------------------------------------------------
if (PART == "shell") shell();
else if (PART == "bezel") translate([0, 0, H_SHELL + T_BEZ]) mirror([0, 0, 1]) bezel();  // face down
else if (PART == "head") rotate([90, 0, 0]) head();  // outer face down
else if (PART == "template") template();
else if (PART == "barrel") { shell(); head_placed(); }  // check view
else {
  color("gainsboro") shell();
  color("dimgray") translate([0, 0, 25]) bezel();  // lifted to show the inside
  color("orange") head_placed();
  standins();
}
