# PlatypusOne demo enclosure, 5" (2026-12-04)

Fast enclosure for the Dec 20 demo. Scope: UNO Q + Media Carrier, Waveshare
5-DSI-TOUCH-A, IMX219 CSI camera, VL53L8CX ToF, BMI270 (if it works). No
battery, no trigger (touch CAPTURE). The UGREEN hub is strapped to the back.

Camera and ToF look out of the top edge (the "barrel"). Outline
**81.1 × 210.3 × 29.4 mm**.

![assembly](out/assembly_iso.png)

## Parts (Ender 3 V2, PLA, no supports)

| Part | File | Orientation | Est. time @ 0.28 mm draft |
|---|---|---|---|
| Sensor head | `out/head.stl` | as exported (outer face down) | ~20 min |
| Bezel | `out/bezel.stl` | as exported (face down) | ~1–1.5 h |
| Shell | `out/shell.stl` | as exported (floor down); runs 210 mm on the bed's Y axis | ~3–3.5 h |

Slicer: 0.28 mm layers, 3 walls, 15 % infill (it's nearly all walls), no
brim unless the corners lift. Times are estimates from the part volumes, not
from a slice.

**Order:** paper template → head → bezel → shell. Each step checks the
dimensions the next print depends on.

## 0. Paper check first (no printer time)

Print `out/template_1to1.svg` from a browser at **100 % / actual size**.
Check the 50 mm bar with calipers. Then lay the real parts on it:

- **Display:** the panel outline (129 × 72.8) and the window inside it. Is the
  black border inside the window on all sides? The FPC end is a guess.
- **UNO Q:** the four hole circles, seen from the front with the board flipped
  (as in your 5" shell). Is the USB-C on the left wall at the bar?
- **Barrel:** the two short lines at the top are the camera board and the ToF
  carrier, seen edge-on.

## Measure before the shell (change the top of the `.scad` file)

| Parameter | Now | What to measure |
|---|---|---|
| `H_SHELL` | 27.0 (your 5" shell) | floor to the top of the UNO Q + carrier stack, plus the FFC bend |
| `DISP_T` | 10.6 (Waveshare) | glass face to the tallest thing on the panel's back |
| `CAM_ZONE` | 12.0 | the depth behind the head for the camera FFC and the **ToF wiring**. Header pins + DuPont sockets need ~18 mm: solder wires or use a right-angle header instead |
| `CAM_*` | Pi camera v2 class | your camera board: hole spacing, lens centre from the top edge |
| `TOF_X`, `TOF_WIN` | window centred on the carrier | where the VL53L8CX die sits on the Pololu carrier |

Regenerate everything:

```sh
for P in shell bezel head; do openscad -D "PART=\"$P\"" -o out/$P.stl platypusone_demo.scad; done
openscad -D 'PART="template"' -o out/template_1to1.svg platypusone_demo.scad
```

(OpenSCAD 2021.01 is at `%LOCALAPPDATA%\Programs\openscad-2021.01`.)

## Assembly

1. **Head:** camera on 4× M2 self-tapping screws from the inside (the lens
   holder goes through the window, the FFC edge toward the back). Put the ToF
   carrier in its pocket, sensor out, and fix it with double-sided tape or a
   dab of hot glue.
2. **Shell:** drop the flipped UNO Q stack onto the pins, with the USB-C at
   the left-wall window. Slide the head down into the side-wall grooves.
3. **IMU:** tape the BMI270 flat to the floor under the display, near the top
   of the display bay. It is then rigid with the camera, and its axes are
   square to the shell for the T3.5 mounting gate.
4. **Display:** rest it on the 8 posts, glass up, with the DSI FFC and the
   Qwiic/camera cables routed under it. Add foam tape on the posts if it
   rattles.
5. **Bezel:** 4× M3 × 10 self-tapping (pan or button head). The lip locates
   the bezel and the glass, and the bezel holds down both the display and
   the head.
6. **Hub:** a 20 mm hook-and-loop strap goes out one back slot, over the
   hub, and in through the other. A short USB-C cable runs into the left-wall
   window.

## Check views

- `out/barrel_end.png`: the top edge from outside (ToF window flared on the left)
- `out/barrel_inside.png`: inside the head (camera pad, ToF pocket)
- `out/template_preview.png`: the paper template
