# PlatypusOne 5" enclosure, option A: release files (2026-12-15)

Source: Fusion `EnclosurePrototype 5in Metal A-Sled` (+ standalone
`Sensor Mount A - Sled`). Units are mm.

## `step_machining/`: upload these to the CNC vendor, one part per row

| File | Part | Material |
|---|---|---|
| `PlatypusOne_A_shell_6061.stp` | Shell, 118.1 × 198 × 33 | 6061-T6 |
| `PlatypusOne_A_lid_6061.stp` | Lid / bezel, 118.1 × 198 × 2.4 | 6061-T6 |
| `PlatypusOne_A_sled_6061.stp` | Camera + ToF sled, 10 × 39.6 × 27 | 6061-T6 |

`PlatypusOne_A_assembly_with_reference_parts.stp` is for **reference only**.
It also contains the UNO Q, the Media Carrier, the panel and the sensor
placeholders. Don't quote it.

STEP doesn't carry Fusion's cosmetic threads, so set **Threads: Yes** and
paste this into the notes:

- **Shell:** M3×0.5 tapped:
  - 5× lid holes: Ø2.5 drill 12 deep from the rim, thread 8
  - 3× UNO Q posts: drill 8, thread 6
  - 4× IMU bosses: drill 5 to the floor, thread 4
- **Lid:** 5× Ø3.4 through with a 90° countersink to Ø6.4 (ISO 10642 M3
  flat heads).
- **Sled:**
  - M2×0.4 tapped: 4× camera (drill 6, thread 5) and 2× ToF (through, 3 mm)
  - M3×0.5 tapped: 2× in the foot from below (drill 4, thread 3.5). Use a
    140° point or flat-bottom drill so the tip doesn't break through the
    foot top 4.8 above.
- Internal corner radii are R3 (R2 at the two screen-bay front corners and
  the boss junctions). The palm knurl is modelled geometry: 90° V-grooves,
  2.0 mm pitch, 0.45 mm deep.
- Finish: as machined, no coating. Deburr all edges.

## `drawings/`: technical drawings for the quote form

| Upload with | Drawing (PDF, under 5 MB) |
|---|---|
| shell STEP | `drawings/PlatypusOne_A_shell_threads.pdf`: 12 tapped holes H1–H12 |
| sled STEP | `drawings/PlatypusOne_A_sled_threads.pdf`: 8 tapped holes S1–S8 |
| lid STEP | `drawings/PlatypusOne_A_lid_holes.pdf`: no threads, 5 countersinks |

PCBWay "Technical drawing" dialog:

- **Threads and tapped holes:** Yes for the shell and sled; No for the lid.
- **Tolerance:** ISO 2768-m (medium). Nothing here needs fine; the panel
  bay has 1 mm per side.

Each table gives the thread (M3x0.5-6H / M2x0.4-6H), tap drill Ø × depth,
full-thread depth, the face the hole starts on, the tap direction, and the
X/Y(/Z) position from a stated datum. Each part has its own drawing; there's
no sheet set. Shell and lid datum: the virtual corner of the left and front
outer faces. Sled datum: Z0 is the bottom of the foot. The drawings are regenerated from
`drawings/holes.json` (read from the Fusion thread features) with
`python drawings/make_drawings.py` (needs PyMuPDF).

## `stl_print/`: for printing

| File | Notes |
|---|---|
| `PlatypusOne_A_shell_print.stl` | Print floor-down. The M3 holes are at Ø2.5, which suits self-tapping M3 in PLA/PETG. |
| `PlatypusOne_A_lid_print.stl` | Print top face down. Exported at 0.02 mm chord / 6°. |
| `PlatypusOne_A_sled_print_PETG.stl` | Printable sled (PETG, PA12): Ø1.5 M2 and Ø2.5 × 3.5 M3 holes, both for self-tapping screws. Every wall is ≥ 1 mm. Exported at 0.02 mm chord / 6°. |

The Fusion file keeps the machined sled. To re-export the print version:

- set `SledM2Hole` = 1.5, `SledM3Hole` = 2.5 and `SledM3Depth` = 3.5;
- suppress the "Sled thread" features;
- unsuppress "Plate tip land z3.7 (print only)". This flattens the 45° knife
  edge the chamfer leaves at the plate's ToF end.

Both changes clear PCBWay's 1 mm minimum wall. Before them, the skin over
the M3 holes was 0.8 mm and the chamfer left a knife edge.

Fasteners: see `../README.md` (lid 5× M3×8 ISO 10642; UNO Q 3× M3×6 pan;
IMU 4× M3×5 pan; sled foot 2× M3 button head from below).
