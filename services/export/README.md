# services/export

CAD and image handoff for measured parts.

- `OutlineExport.hpp` — a traced silhouette (`geometry::Outline2`) as
  **Outline Forge JSON** (mesh2cad's importer schema, the same one the Tab5
  ShadowScan applet writes) and as **DXF R12** in millimetres (Fusion 360
  sketch import, KiCad board edges).
- `SheetProfile.hpp`: the circles, straight sides and arcs (slots, fillets)
  behind a traced outline, each with how far the outline is from it.
- `StepExport.hpp`: such a profile and a thickness as a STEP solid. Used by
  `tools/capture_to_step`.
- `Png.hpp` — dependency-free PNG encoder for session artifacts.

Planned (ROADMAP): STL/OBJ/PLY writers over `geometry::Mesh`.

Layering: depends only on `platypus::geometry`. Functions return file
contents; the caller decides where they go.
