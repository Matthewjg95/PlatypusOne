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
| `--set hole1=8.71` | A size measured with calipers; replaces the photo's value. Any size of the report: `outer.side1`, `outer.radius2`, `hole1.width`, or a distance: `hole1-outer.side2`. Repeat for more |
| `--truth outer=19.12` | Prints the size error of the photo. Does not change the part |
| `--reference-mm MM` | Side of the square, if it is not 20 mm |
| `--as-traced` | Does not look for the edge beyond a glint (see below) |
| `--as-photographed` | Leaves lens and tilt in (see below) |

Run it once, read the sizes, measure what matters, run it again with `--set`. The photo's own
value stays in the report. In CAD, holes are real cylinders and straight sides real planes, so a
hole can be picked and resized; there is no mesh.

## What it recognizes

- Round and straight-sided outlines, with any number of such holes.
- **Slots**: reported as `hole1.width` and `hole1.length` (overall, ends included).
- **Straight sides with arcs between them**: rounded corners, fillets, a disc with a flat.
  Reported as `outer.side1` and `outer.radius1`. A side counts to where it would meet the next
  one without the arc, as on a drawing.

In the STEP file every arc is a real cylinder face with its radius. An arc is made tangent to the
sides beside it unless the outline contradicts that. This is an assumption: a real kink of less
than about 12 degrees disappears.

Two arcs that meet without a straight side between them, ovals and free curves come through as short
straight pieces, and a warning says so. An uneven round edge also gives a warning. Nothing is
snapped to round numbers or right angles.

Small corners are the weak spot. Below about 10 px radius (1 mm in the usual photo) a rounded corner
often reads as a sharp or a cut one, and where it is found a side was up to 0.95 mm off. A small
sharp step was read as an arc in 2 of 128 drawn parts. An oval that is less than about 10 % out of
round still reads as a circle; 1 of 128 drawn ovals came out as a plate with four round corners.

## Entering measured sizes

`--set` changes one outline at a time, and the rest of that outline follows:

- Sides keep their direction, and radii that were not entered stay. One long side of a plate entered
  as 32.4 mm: the plate stays a rectangle, and the opposite side grows by the same amount.
- Smooth joints stay smooth. A tab with a round end gets a rounder end when it gets wider.
- Everything moves as little as possible, so a plate grows to both sides of its middle. Holes stay
  where the photo shows them, unless a distance says otherwise (below).
- Only if the entered sizes cannot be met that way do radii change, and only then directions: with
  both long sides entered as 32.4 mm the short sides become parallel.
- A slot keeps its middle and its axis.

The report marks each size that was entered, and each that followed. Sizes that do not fit together
are refused, not averaged. A value more than 1 mm and 10 % away from the photo gives a warning,
because it is probably meant for another side. An outline that came through as short straight pieces
has no sizes to enter.

## Entering where a hole is

| `--set` | Measured |
|---|---|
| `hole1-outer.side2=17.2` | middle of the hole square to that side |
| `hole1-hole2=24` | middle to middle |
| `hole1-hole2.wall=11` | the material between two round holes, as calipers read it |
| `hole1-outer.side2.wall=9` | the material between a round hole and a side |
| `hole1-outer=0` | the bore is in the middle of a round part |

The report lists every middle-to-middle and middle-to-side distance under these names. `.wall` uses
the diameters of the report, so enter those too if they are off.

- Distances move holes only. All sizes and the outline stay, and an entered side counts where
  `--set` put it, not where the photo had it.
- The holes move as little as possible together. One distance to a side moves one hole, square to
  that side; a distance between two holes moves both by half, unless something else holds one.
  The report says how far each hole moved.
- Distances that contradict each other are refused, and the message names the one that does not fit
  and what the others make of it. Within 0.03 mm (assumed: usual calipers) it is no contradiction;
  then the others count and the report says so.
- Only round holes and slots have a middle to measure from. Other holes stay where they are, slots
  keep their direction, and along the axis of a slotted part nothing but its middle can be used.

Why this matters: in the one real photo (`scan-0053`) the bore of the washer reads 0.43 mm off the
middle, more than any size is off. With `--as-traced` it reads 0.11 mm, and an earlier circle fit
of the same photo gave 0.15 mm (`RUN_RECORD.md` there). So most of it comes from moving the edge out
beyond the glint (below), which happens on one quarter only. Nobody measured how central the real bore
is, so which of them is right is open: for the washer, enter `hole1-outer`. Checked on worked-out
cases and 1200 random sets of distances, not on a part with measured hole positions.

## The middle of an uneven circle

A notch where a glint was, or a bump of shadow, pulls the middle of the area aside. So where a round
edge strays by more than 1.5 px, the circle is fitted to the rest, middle and diameter, and the
report says through how much of the edge it goes. Only if at least 60 % of the edge is left, with no
gap over 140 degrees, and that rest is round to 0.5 px; otherwise the circle of equal area stays.
An edge without strays is measured as before.

Drawn rings, 40 each, with the bore at a known place up to 1.4 mm off the middle. Error of that
place, middle of the area -> this fit:

| Drawn photo | Mean | Worst | The same on 40 other parts |
|---|---|---|---|
| Nothing special | 0.004 mm | 0.014 mm | 0.005, worst 0.010 mm |
| Glint on the rim | 0.061 -> 0.025 mm | 0.33 -> 0.06 mm | 0.056 -> 0.023, worst 0.29 -> 0.05 mm |
| Glint no brighter than paper | 0.123 -> 0.048 mm | 0.36 -> 0.36 mm | 0.154 -> 0.080, worst 0.30 -> 0.27 mm |
| Shadow on one side | 0.006 -> 0.007 mm | 0.01 -> 0.06 mm | 0.006 -> 0.009, worst 0.01 -> 0.07 mm |

Shadow shifts rim and bore the same way, so there the middle of the area looked better than it was;
the middle of the rim itself improves a little (0.068 -> 0.066 mm). These numbers are for the rings
still seen as round: with a glint 8 to 12 of 40 were not, with a dim one 18 to 26, and with a glint
in the bore as well nearly none. **The washer does not change**: its edge strays
all the way round, so no circle fits most of it, and the old value and the warning stay.
Repeat with `PLATYPUS_RIM_CASES=40 ./platypus_tests`, other parts with `PLATYPUS_RIM_SEED=1000`.

## How exact

| Part | Largest size error | Kind of evidence |
|---|---|---|
| Example plate, 34 x 40 mm, five holes | 0.01 mm | drawn, not photographed |
| 128 slots as holes and 128 slotted outlines, 3 to 14 mm wide, any angle | 0.06 mm (width, length) | drawn |
| 124 rounded plates, radius 1 mm or more | 0.26 mm (side or radius) | drawn |
| Steel washer, `scan-0053`: outer 19.12 mm, bore 8.71 mm | **0.28 mm** (outer), 0.03 mm (bore) | one real photo, calipers |

The washer still reads small, and the part's height above the paper is not corrected. Until more
photos exist, use `--set` for every size that has to fit.

## Lens and tilt

One scale from the area of the square is only right at the square. The lens bends the picture, and
a tilted camera squashes it. The sides of the square are straight in reality, so their bow in the
photo gives the lens (one number), and the straightened sides give the tilt. The photo is drawn
again without both, and everything else works on that picture (`services/vision`,
`StraightPhoto.hpp`). The report names lens, tilt, and what the doubt about the lens means for a
length at the part. If the square says too little, nothing is corrected and a warning says so.

Drawn photos, 60 each: a camera tilted by 0 to 10 degrees, a lens of -10 to +15 % at the corner,
0.13 mm per px, ring or plate anywhere beside the square. Worst size of each part, in % of it:

| Drawn photo | rms | Worst | Shape lost |
|---|---|---|---|
| Nothing to correct | 0.11 -> 0.29 % | 0.24 -> 0.58 % | 0 |
| Tilt | 3.40 -> 0.38 % | 8.8 -> 1.4 % | 0 |
| Lens | 2.83 -> 0.50 % | 5.8 -> 2.3 % | 3 -> 0 |
| Lens and tilt | 4.30 -> 0.40 % | 10.4 -> 1.1 % | 5 -> 0 |
| The same, middle of the lens 12 px off the picture's | 4.00 -> 0.54 % | 9.0 -> 1.2 % | 3 -> 0 |
| The same, a lens that needs two numbers | 4.28 -> 0.72 % | 8.8 -> 2.2 % | 1 -> 0 |
| The same, grey part instead of black | 4.58 -> 0.89 % | 11.0 -> 1.8 % | 7 -> 0 |

Left: `--as-photographed`, right: as it is now. The first line is the price when there is nothing to
correct. The stated doubt covers the error in 57 to 60 of 60 in the first four lines, but only 51 to
53 where the lens is not what was assumed, and 37 for grey parts: it speaks about the lens alone.
Grey parts are worse because one brightness limit for the black square and a grey part cuts the
part's edge in another place; that is not corrected. Repeat with
`PLATYPUS_LENS_CASES=60 ./platypus_tests`.

**The real washer:** lens 10.9 % (mesh2cad's own fit of this photo: 11 %), tilt 6 degrees, and the
sides of the square stray by 0.13 instead of 0.37 px. Outer diameter 0.32 -> 0.28 mm too small, bore
0.06 -> 0.03 mm, bore off the middle 0.52 -> 0.43 mm. The first version of the edge search gave 0.23
and 0.01 mm there, but was worse on the drawn photos, so it was not kept. One photo, no proof.

Not corrected: the part's upper face lies nearer to the camera than the paper and reads too large by
thickness / camera distance; a print that is not square or not flat. The photo must not be cropped,
because the lens is taken to be centred in it. Scout's own screen still measures as photographed.

## Glints on the rim

A rounded metal rim reflects the lamp, and the bright strip was taken for paper: 0.72 mm on the
washer. Outside that strip there is a thin dark line of rim, then the paper. Where the tool sees
this, it moves the outer edge out to the far side of the line and says how much of the edge it
moved (`services/vision`, `RimGlint.hpp`). It does not assume any shape.

Drawn photos with a simple model of light and camera, 40 parts each (19 mm rings and plates with a
slot). The limits were set on other drawn parts than these.

| Drawn photo | Mean error of the outer size | Shape not recognized |
|---|---|---|
| Glint | 0.10 -> 0.05 mm | 13 -> 6 |
| Glint, shadow on the other side | 0.05 -> 0.04 mm | 14 -> 9 |
| Glint with shadow all round | 0.08 -> 0.08 mm | 5 -> 2 |
| Shadow only | 0.07 mm, unchanged | 0 |
| Dust or a hair 2 to 8 px beside the part | 0.05 mm, unchanged | 0 |

Left: as traced, right: with the line looked for. Both with the circle fit above; without it they
were 0.19 -> 0.07, 0.12 -> 0.04 and 0.10 -> 0.08 mm. All with `--as-photographed`; no lens is drawn. Repeat with `PLATYPUS_RIM_CASES=40 ./platypus_tests`.

What it does not do:

- A glint no brighter than the paper counts only where it continues a brighter one; otherwise it
  could be paper between the part and a hair. A glint without a dark line outside stays a notch.
- Holes stay as traced. On the washer's bore the dark line was the wall of the hole, seen at a slant,
  and following it made the bore 0.41 mm too small instead of 0.06 mm.
- The rim is searched up to 1 mm beyond the traced edge: assumed, not measured.

That the washer got better is one photo, and it was looked at while this was built. It shows that
the dark line exists on a real part, not how exact the next part will be.

## Checking a file with a CAD kernel

`python tools/capture_to_step/check_step.py part.step` reads it with OpenCascade (needs
`pip install build123d`) and reports solid, size and faces. The writer itself needs no CAD library,
so the tool also builds on the UNO Q (not tried there yet).
