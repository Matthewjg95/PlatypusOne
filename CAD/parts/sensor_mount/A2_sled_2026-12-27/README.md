# Sensor mount A2: sled, camera holes corrected (2026-12-27)

| File | Use |
|---|---|
| `sensor_mount_A2_6061.step` | CNC (6061-T6). Upload with the drawing below. |
| `sensor_mount_A2_threads.pdf` (+ `.svg`, `_preview.png`) | PCBWay technical drawing: S1–S8 tapped holes |
| `sensor_mount_A2_print_PETG.stl` | Print (PETG). Ø1.5 M2 holes for self-tapping screws. |
| `make_A2.py` | Builds both files from A1 (`step` and `print` modes) |
| `make_drawing_A2.py`, `holes_A2.json` | Builds the drawing |
| `render_*.png` | Camera face, bare and with the board (green) |

## What was wrong in A1

A1 used `CamHoleDY` × `CamHoleDZ` = 21 × 20, "estimated from the photo", with
the lens centred on a 25 × 24 board. The B0183/B0394 is a drop-in for the
Raspberry Pi Camera Module v2. The official v2 drawing (RPI-CAM-V2_1,
Raspberry Pi doc RP-008149-DS-1) gives:

- board 25 × 23.862, R2 corners;
- 4× Ø2.2 holes, 2 mm in from the edges, **21 × 12.5** pitch;
- lens centred across the 25 mm width, **9.462 from the connector edge**,
  0.1 mm off the inner hole row.

## Changes from A1

- **Board mounts connector-DOWN.** The lens window is fixed at z 15.
  Connector-up would put the board's lower edge at z 0.6, through the z 2
  floor. Connector-down, the board spans z 5.54–29.40 and the FFC leaves the
  bottom edge with 3.5 mm to the floor.
- **Camera holes** S1–S4 at y 161.5 / 182.5, z 27.40 and 14.90 (drawing:
  Y 16.30 / 37.30, Z 25.40 / 12.90 from the sled datum). They are blind M2,
  tap drill Ø1.6 × 6 with 5 mm of full thread, all on Ø4.6 bosses.
- The S1/S2 bosses stand 0.7 above the plate top (to z 29.7), giving 1.5 mm
  of wall over the hole. Overall height is now 27.7.
- A1's z 25 bosses are removed, and its z 5 camera holes in the foot are
  filled.
- ToF holes S5/S6, foot M3 holes S7/S8 and everything else are unchanged from
  A1.

## Checks done

- STEP: one valid solid.
- Mesh boolean check against the option-A shell and lid print STLs, a
  25 × 23.862 × 1.0 board envelope (connector-down) and a Ø16 lens: zero
  overlap. All four new holes are open and 6 mm deep.
- **Not printed, machined or fit-checked.**
- Not modelled: the M12 lens holder footprint, the board's back-side parts
  and the FFC fold under the board. Lens barrel to camera boss is 0.2 mm, as in
  A1. The FFC fold is the first thing to check on a print.

## Carry into Fusion (source of truth)

- `CamHoleDY` = 21, `CamHoleDZ` = 12.5; hole rows at z 14.90 and 27.40.
- Camera envelope: 25 × 23.862, connector edge down, lens 9.462 from it.
- Let the upper bosses rise to z 29.7, or move the plate top up.
- Fusion README: "FFC must leave the camera's top edge" → bottom edge.
- Re-export into a new `A3_*` folder here. Don't overwrite A2.

## Regenerate

```
python make_A2.py step  ../A1_sled_2026-12-15/sensor_mount_A1_6061.step sensor_mount_A2_6061.step
python make_A2.py print ../A1_sled_2026-12-15/sensor_mount_A1_print_PETG.stl sensor_mount_A2_print_PETG.stl
python make_drawing_A2.py
```

Needs `cadquery-ocp`, `trimesh`, `manifold3d`, `pymupdf`.
