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

## Where the old folders went

Everything from `claude/trigger-imu-shell` (pull request 59) now has a place here.
Files were copied byte for byte and renamed; `.stp` became `.step`.

| Was | Now |
|---|---|
| sled files in `enclosure_5in_fusion/` | `parts/sensor_mount/` (A0, A1, A2, B, C) |
| shell files in `enclosure_5in_fusion/` | `parts/shell/` |
| lid and bezel files in `enclosure_5in_fusion/` | `parts/lid/` |
| `enclosure_5in_fusion/` assemblies, overview renders, README, `release_A/README.md` | `assemblies/enclosure_5in_metal/` |
| `enclosure_5in_fusion/milestone1_printed/` | `assemblies/enclosure_5in_M1/`, `parts/shell/P1_*`, `parts/lid/P2_*` |
| `release_A/drawings/make_drawings.py`, `holes.json` | `make_drawing_shell.py` and `make_drawing_lid.py`, each with its own `holes_A1.json`. The sled part lives on in `parts/sensor_mount/A2_*/make_drawing_A2.py`. |
| `enclosure_5in_demo/` | `assemblies/enclosure_5in_demo/` |
| `5inEnclosureProto.stl`, `EnclosurePrototype5 Display Print.stl` | `assemblies/enclosure_5in_proto/` |
| `test_stands/` | `fixtures/unoq_stands/` |
| `hardware/fixtures/camera_test_bracket/` | `fixtures/camera_test_block/` |
| `hardware/fixtures/enclosure_prototype_lid/` | `parts/lid/P1_tall_proto_2026-11-25/` |
