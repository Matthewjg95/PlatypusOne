# CAD layout

**One folder per physical part, with every iteration of that part inside it.**
Assemblies point at part revisions instead of owning copies of them.

```
CAD/
  parts/<part>/                      one physical part (sensor_mount, shell, lid, ...)
    README.md                        revision table: rev, date, status, what changed, used by
    <rev>_<concept>_<YYYY-MM-DD>/    one iteration, never edited after it's released
      <part>_<rev>_<variant>.<ext>   variant = 6061 | print_PETG | print | threads | ...
      render_*.png
      make_*.py                      any script that produced a file in this folder
  assemblies/<assembly>/             Fusion .f3d, assembly STEPs, overview renders,
    README.md                        and a BOM that lists which part revisions it uses
  fixtures/<fixture>/                bench and test fixtures that never ship
```

## Rules

- **Revisions:** the letter is the design concept (A sled, B standoffs,
  C cassette); the number is the iteration (A0, A1, A2). Prototype-only
  parts use P1, P2, ...
- **Never overwrite a revision.** A change is a new folder. The part README
  marks one revision **current** and the rest **superseded** or **frozen**
  (a kept alternative).
- **Machining files travel together.** STEP, print STL and drawing for the
  same revision sit in the same folder, so a quote can't pair a STEP with the
  wrong drawing.
- **Fusion is the source of truth.** A revision made outside Fusion (scripted
  edit) keeps its script beside the output, and its README lists exactly what
  to carry back into Fusion.
- **Units:** mm. Coordinates are the assembly frame unless a drawing states a
  local datum.

## Migration status

Done on `claude/keen-johnson-ycilob`:

| Was | Now |
|---|---|
| sled files across `enclosure_5in_fusion/metal_iterations/{A_sled,B_standoffs,C_cassette}` and `release_A/{step_machining,stl_print,drawings}` (branch `claude/trigger-imu-shell`) | `parts/sensor_mount/` (A0, A1, A2, B, C), copied |
| `hardware/fixtures/camera_test_bracket/` | `fixtures/camera_test_block/` |
| `hardware/fixtures/enclosure_prototype_lid/` | `parts/lid/P1_tall_proto_2026-11-25/` |

Still to move. These live on `claude/trigger-imu-shell`; do it there, or after
that branch merges:

| From `CAD/enclosure_5in_fusion/` | To |
|---|---|
| `release_A/step_machining/PlatypusOne_A_shell_6061.stp`, `release_A/stl_print/PlatypusOne_A_shell_print.stl`, `release_A/drawings/PlatypusOne_A_shell_threads.*`, `release_A/cost_down_R2/*`, `metal_iterations/*/*_shell_6061.stl` | `parts/shell/` (A1, A1-R2a, A1-R2b, base/B/C iterations) |
| `release_A/step_machining/PlatypusOne_A_lid_6061.stp`, `release_A/stl_print/PlatypusOne_A_lid_print.stl`, `release_A/drawings/PlatypusOne_A_lid_holes.*`, `metal_iterations/*/*_bezel_6061.step`, `milestone1_printed/bezel_M1.stl` | `parts/lid/` |
| `metal_iterations/*/*.f3d`, `*_assembly.step`, overview/exploded renders, `release_A/step_machining/PlatypusOne_A_assembly_with_reference_parts.stp`, `milestone1_printed/` | `assemblies/enclosure_5in_metal/` (base, A, B, C) and `assemblies/enclosure_5in_M1/` |
| `release_A/drawings/make_drawings.py`, `holes.json` | split per part next to each drawing (as `parts/sensor_mount/A2_*/make_drawing_A2.py` already is) |
| `CAD/enclosure_5in_demo/`, `CAD/test_stands/`, `CAD/*.stl` at the top level | `assemblies/enclosure_5in_demo/`, `fixtures/unoq_stands/`, `assemblies/enclosure_5in_proto/` |

Once those moves land, delete the copies the sled was taken from (its
`release_A` sled STEP/STL/drawing still carry the wrong 21 × 20 camera
pattern) so there is only one place to look.
