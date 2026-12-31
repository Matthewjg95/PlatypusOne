# capture_to_step

One stored photo in, one editable STEP file out.

```
capture_to_step CAPTURE --thickness 3 --out bracket.step
capture_to_step --example --out plate.step        # no photo needed
```

`CAPTURE` is a folder the kiosk saved (`observations/scan-0001`) or one file in it:
`source.yuyv`, `source.ppm` or `raw.json`. The photo must show the part and the dark 20 mm square
from above, as for every Scout capture.

| Option | Meaning |
|---|---|
| `--thickness MM` | Required. A photo from above does not show it |
| `--set hole1=8.71` | A circle's diameter measured with calipers; replaces the photo's value |
| `--truth outer=19.12` | Prints the size error of the photo. Does not change the part |
| `--reference-mm MM` | Side of the square, if it is not 20 mm |

Run it once, read the sizes, measure what matters, run it again with `--set`. The photo's own
value stays in the report. In CAD, holes are real cylinders and straight sides real planes, so a
hole can be picked and resized; there is no mesh.

## What it recognizes

Round and straight-sided outlines, with any number of such holes. Arcs, slots and fillets come
through as short straight pieces, and a warning says so. An uneven round edge also gives a warning.
Nothing is snapped to round numbers or right angles.

## How exact

| Part | Largest size error | Kind of evidence |
|---|---|---|
| Example plate, 34 x 40 mm, five holes | 0.01 mm | drawn, not photographed |
| Steel washer, `scan-0053`: outer 19.12 mm, bore 8.71 mm | **0.72 mm** (outer), 0.06 mm (bore) | one real photo, calipers |

The washer reads small because a glint on its rounded rim is taken for paper. A circle fit that
ignores the notches was tried and was worse (18.08 instead of 18.40 mm), so nothing was tuned to
this one photo. The part's height above the paper is not corrected either. Until more photos exist,
use `--set` for every size that has to fit.

## Checking a file with a CAD kernel

`python tools/capture_to_step/check_step.py part.step` reads it with OpenCascade (needs
`pip install build123d`) and reports solid, size and faces. The writer itself needs no CAD library,
so the tool also builds on the UNO Q (not tried there yet).
