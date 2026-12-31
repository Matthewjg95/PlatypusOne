# Shell cost-down options (rev R2, 2026-12-16)

The PCBWay instant quote for the 6061 shell was $134.28. After the engineer's
review it was $342.34. The sled ($37.68, rev A1) and the lid ($58.91) are unchanged
here.

Fusion: `EnclosurePrototype 5in Metal A-Sled R2 (cost-down)` is a fork of A.
A itself is untouched.

## What drives the cost

- **Palm knurl.** It's 8,349 of the shell's faces, every one of them a V-groove
  facet. The rest of the shell is 167 faces. A crosshatch of 0.45 mm V-grooves
  needs an engraving pass, and it makes the model slow to program and review.
  This is the likely reason for the review change.
- **3D blends at the floor.** The R4 bottom edge is filleted *before* the
  shell, so the inside floor-to-wall corner is an R2 round. It meets the
  corners through 2 spheres and 4 NURBS patches, which need 3D finishing deep in
  the pocket.
- **Inherent to the design:**
  - a 31 mm deep pocket with 2 mm walls
  - 4 setups (top, bottom, right-side windows, left-side USB-C)
  - 12 tapped holes

## Options

| File | Change from A | Faces | Notes |
|---|---|---|---|
| `A1-R2a_no_knurl_2026-12-16/shell_A1-R2a_6061.step` | knurl removed | 167 | Nothing else changes. Same outside, R4 bottom edge. |
| `A1-R2b_no_knurl_R2_bottom_2026-12-16/shell_A1-R2b_6061.step` | knurl removed, bottom edge R4 → R2 | 151 | Fully 2.5D: no sphere/NURBS faces, square inside floor corner. Slightly crisper bottom edge in the hand. |

Each option has a matching drawing: `shell_A1-R2a_threads.pdf` and
`shell_A1-R2b_threads.pdf`, in the same folders. The holes are identical to A.

Both are one solid with no sharp internal vertical corners, no new
interferences, and the same holes, slots and windows. The only contact is
the known UNO Q PCB-on-post touch.

The Fusion file is saved as R2a. To see R2b, set `R_Bottom` to 2 mm. The
junction fillets "Boss-wall junction …" (155/156) then compute from cached
edges, so re-pick their edges if R2b is chosen.

## Tried and rejected

`R_DeepMin` is a new parameter that sets the smallest internal vertical
radius. Raising it to R3, which would let one 6 mm cutter do every corner:

- clips the panel corners in the screen bay (0.92 mm³), and
- fails at the back-left pillar's back-wall junction, where an R3 runs into
  the H6 UNO Q post.

It stays at 2 mm. Only the two pillar junctions are full depth, so this costs
little.

## Quote tips

- Ask the rep what drove the $134 → $342 change before re-uploading, so the
  right option gets chosen.
- Re-quote R2a first, which is the smallest change. Then R2b if it's still high.
- The palm grip can come back cheaply later: a printed TPU pad, or the
  bolt-on printed grip from the Hackster render.
