# Printed A-sled: camera hole fix (2026-12-27)

`PlatypusOne_A_sled_print_PETG_camfix.stl` replaces `PlatypusOne_A_sled_print_PETG.stl`
(on `claude/trigger-imu-shell`) for printing. Only the camera mounting changed.

## What was wrong

The Fusion sled used `CamHoleDY` × `CamHoleDZ` = 21 × 20, "estimated from the
photo", with the lens assumed centred on a 25 × 24 board. The B0183/B0394 is
sold as a drop-in for the Raspberry Pi Camera Module v2. The official v2
drawing (RPI-CAM-V2_1, Raspberry Pi doc RP-008149-DS-1) gives:

- board 25 × 23.862, R2 corners
- 4× Ø2.2 holes, 2 mm in from the edges, **21 × 12.5** pitch
- lens centred across the 25 mm width, **9.462 mm from the connector edge**,
  0.1 mm off the inner hole row (14.4 vs 14.5 from the far edge)

## Why the board is now connector-DOWN

The shell's lens window is fixed at y 172, z 15. Connector-up (as the old
README said) puts the board's lower edge at z 0.6, through the z 2 floor.
Connector-down puts the board at z 5.54–29.40. The FFC leaves the bottom
edge with 3.5 mm to the floor and has to fold back along the floor.

## New holes (axis +X, from the board face x 106.1)

| y | z | row |
|---|---|---|
| 161.5, 182.5 | 14.90 | inner (lens) row |
| 161.5, 182.5 | 27.40 | outer row (bosses trimmed flat at the sled top, z 29) |

Ø1.5 × 6 deep, for M2 self-tapping screws, on Ø4.6 bosses. The old z 25 bosses are
removed and the old z 5 holes in the foot are filled.

Check against the shell + lid print STLs: no overlap for the sled, the board
envelope or a Ø16 lens. The sled is one watertight body. **Not printed or
fit-checked yet.** The lens-holder footprint and board thickness are not
modelled. 0.2 mm lens-to-boss clearance is inherited from the original.

Regenerate: `python fix_sled_camera_holes.py PlatypusOne_A_sled_print_PETG.stl PlatypusOne_A_sled_print_PETG_camfix.stl`

## Carry into Fusion (source of truth)

- `CamHoleDY` = 21, `CamHoleDZ` = 12.5
- Hole rows at z 14.90 and 27.40; drop the lens-centred assumption
- Camera envelope: 25 × 23.862, connector edge down, lens 9.462 from it
- README "FFC must leave the camera's top edge" → bottom edge
- Re-export the machined sled too. The CNC STEP/drawing (S3–S6) still
  carry 21 × 20.
