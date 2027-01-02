# 3D viewer

The shell's 3D VIEWER card (issue #51, stage 3): turns STL files around on the device.

- **Use:** put `*.stl` files (binary or ASCII) in one folder and start `scout_kiosk --shell --models DIR`
  (default `models`). Drag to turn; NEXT or board button A shows the next model; the view button or
  board button B steps through ISO, FRONT, RIGHT and TOP; `-` and `+` zoom.
- **No files:** a built-in stepped block, labelled as an example and not a scan.
- **On a PC:** `ui_preview --viewer-demo MODELS_DIR OUTDIR` writes a picture of every model and view, with drawing times.
- **Limits:** 64 MB and 1,000,000 triangles per file, 200 files. A damaged file is refused with a reason.
- **Sizes** are the box around the part along the file's own axes. STL has no units; millimetres are assumed and the
  screen says so. They are sizes of the file, not measurements of a part.

`Stl` reads, `MeshView` draws (CPU z-buffer, orthographic, Z up), `ViewerApplet` is the screen. While the view moves it
is drawn at half size and sharpens after 180 ms.

**Not checked yet:** speed and touch on the UNO Q itself. If turning is slow there, lower the size drawn while moving.
