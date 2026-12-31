# PlatypusOne 5" enclosure: Fusion files (2026-12-12)

All of the source lives in the Fusion **PlatypusOne** project. This folder holds
local copies of the assemblies (.f3d, STEP) and render images. The parts are in
`CAD/parts/`.

## Part revisions

| Assembly | Status | Shell | Lid | Sensor mount |
|---|---|---|---|---|
| `A1_sled_2026-12-15/` ([release notes](A1_sled_2026-12-15/README.md)) | **current** | A1 (or A1-R2a / A1-R2b, cost-down) | A1 | **A2** (the STEP still shows A1) |
| `A0_sled_2026-12-14/` | superseded | A0 | A0 | A0 |
| `base_2026-12-12/` | frozen | base | base | none |
| `B_standoffs_2026-12-12/` | frozen | B | B | B |
| `C_cassette_2026-12-12/` | frozen | C | C | C |

- The only `.f3d` of option A here is the A0 export of 2026-12-14. It predates the
  sled change of 2026-12-16 and sled A2. The live file is in Fusion.
- `render_overview.png` and `render_bottom.png` in `base_2026-12-12/` were also
  filed, byte for byte the same, under B and C (the overview under A too). They
  are kept once.

**The notes below are from 2026-12-12 to 12-15 and describe sled A1.** Sled A2
(2026-12-27) replaced its camera pattern: 21 × 12.5 instead of 21 × 20, board
mounted connector-down, and the FFC leaves the camera's **bottom** edge.

## Fusion files

| Fusion file | What it is |
|---|---|
| `EnclosurePrototype 5in` | **MILESTONE 1** (printed). 5" panel fit, UNO Q moved back 3 mm, panel posts, 1 mm sensor slots, bezel lid with 3× M3. Copy in [`../enclosure_5in_M1/`](../enclosure_5in_M1/README.md). |
| `EnclosurePrototype 5in Metal` | Metal base: CNC 6061 shell and bezel, no sensor mount |
| `… Metal A-Sled` | Option A: printed sled, 2× M3 from below |
| `… Metal B-Standoffs` | Option B: brass standoffs on M2 flat heads through the sensor wall |
| `… Metal C-Cassette` | Option C: drop-in printed cassette, clamped by the bezel |

Every file was checked the same way: the timeline is healthy, and Fusion's
interference check finds nothing between the shell, bezel, 5" panel, UNO Q and
the camera/ToF envelopes. The sensors and mounts touch where intended
(minimum distance 0).

## What changed from the printed milestone to the metal base

The outline, L-shape, UNO Q position and screen position are unchanged, and
the sensors still look out of the pod's side face. Changes:

- **Rounded corners, machinable radii.** The outer corners are filleted
  *before* the shell, so the wall stays 2 mm and the inside corners come out
  as cutter radii:

  | Corner | Outside | Inside |
  |---|---|---|
  | Back corner (in the hand) | R8 | R6 |
  | Screen end | R4.5 | R2.5. The panel corners only clear ≤ R2.5. This is just 15 mm deep, because the ledges fill the corner below. |
  | Sensor face | R5 | R3. Keeps 40 mm of flat face for the windows. |
  | Pod/body junction | R3 | — |

  Plus an **R4 bottom edge** (for the palm and the table), also filleted
  before the shell, so the floor-to-wall corner inside is R2 and the wall
  stays 2 mm (needs an R2 bull-nose cutter). R1.2 on the bezel's top edge.
  The bezel corners match the shell.
- **RF slots:** 3 obround slots, 4 × 62 mm, through the floor under the UNO
  Q's Wi-Fi/BT module (U2901, top side, which faces the floor on the flipped
  board; datasheet §2.2.2). 62 mm is half a wavelength at 2.4 GHz.
  *Small holes or a waffle would block it* (a microwave-door mesh); long
  slots let it out. They also vent the floor-facing side of the board.
  Requirement MECH-003 still needs a connectivity test (see Cautions).
- **IMU mount:** the SparkFun Qwiic BMI270 sits flat under the display at
  x 50–75.4, y 95–120.4, on 4 machined Ø5 × 5 bosses tapped M2.5. A datum
  fence along the board's −y edge squares its axes to the shell for the
  T3.5 mounting gate. It is 8.5 mm under the panel, away from the slots,
  and on the same machined part as the sensor wall.
- **Panel posts → continuous ledges** (1.5 mm under the panel's edge, top at
  z 18.05). Fewer toolpaths. The left ledge stops at y 110 so the display FFC
  has a path. R3 on the 4 inside corners where the ledges end or meet.
- **No 1 mm slots and no raised pod pad.** Thin slots are slow and expensive
  in aluminium.
- **Sensor windows:** a Ø17 lens hole and a 10 × 10 ToF aperture (R1.5),
  both deburred 0.5 mm. Axes at z 15; ToF y 151, camera y 172.
- **Bezel bosses moved 1 mm into the walls.** Before, they only touched the
  walls tangentially, leaving a crevice no cutter can reach. The lid's holes
  moved with them.
- **Material:** 6061. Shell ≈ 228 g, bezel ≈ 59 g.
- **Printed mounts (A, C):** bottoms relieved 2.2 mm along the walls to
  clear the inside R2. In **B**, the sensor axis is raised to z 16 (windows,
  holes, standoffs) so the lower camera standoffs clear it.

## Option A is the build (2026-12-14)

Only `… Metal A-Sled` is current. The base, B and C files are frozen at the
2026-12-12 state (no sweep, no machinability pass). Each mount is also saved
on its own: `Sensor Mount A - Sled`, `Sensor Mount B - Standoffs`,
`Sensor Mount C - Cassette`.

Changes in A since the 12th:

- **Head-to-body sweep R20** (`R_Inside`), like the Hackster render. The lid
  outline follows it. The lid's front corners are now R4.5 to match the
  shell; they were still R8, which left a visible step.
- **UNO Q position vs. the print you tested:** +3 mm in y (Milestone 1, to
  make room for the 121 mm panel; a real move). Also +1 mm in z and +0.3 mm
  in x, which only correct the model: the board now rests on the 11 mm
  standoffs instead of sitting 1 mm inside them, and it no longer overlaps
  the left wall. The USB-C cutout follows the board.
- **Front-left UNO post removed.** It hits the shield header, which is why
  the original v9 trimmed it (Extrude14). The UNO Q sits on 3 M3 posts.
- **Wall pillars instead of round bosses** for all 4 wall-mounted lid
  screws. These are blocks merged into the walls with R3 inside corners, so
  there are no thin slots or crevices next to them. The holes moved inward:
  chin (8, −2) and (75.1, −2), back (6.5, 184) and (77.5, 184). The
  countersinks keep at least 1 mm of flat before the edge round. The pod
  boss (88.6, 144.5) stands free.
- **All inside vertical corners R3 (6 mm cutter)**, except the two front
  corners of the screen bay above the ledge, which are R2 (4 mm cutter): the
  panel corner only clears an inside radius of 2.5 mm or less.
- **Lid lip removed.** The lid is now a one-sided part (3 mm stock instead
  of 5 mm, one main setup). The 5 countersunk M3s centre it.
- **IMU fence shortened** to x 57–68, so there's no 0.24 mm crevice
  against the IMU bosses.
- **Sled is machinable 6061:** M2 tapped holes (camera ×4, ToF ×2), M3
  tapped holes in the foot (×2, M3 × 5 button heads from below), ToF
  aperture R1.5. **To print an iteration instead:** set `SledM2Hole` = 1.8
  and `SledM3Hole` = 4.0, and suppress the "Sled thread" features.
- **Media Carrier = Arduino's real model** (ASX00083 STEP from
  docs.arduino.cc/resources/models/ASX00083-step.zip). It is flipped about
  its long axis so its pass-through pins go into the UNO Q's connector bars;
  JMEDIA (camera/display) is on the USB-C side. Height comes from your caliper
  stack (UNO Q + carrier = 23.8 mm; UNO Q board to its tallest header =
  8.86 mm). Header tips are at z 4.14, so the top of the stack is at
  z 27.94 (the jacks / FFC connectors face the lid). That leaves **5.06 mm
  under the lid**. Tight spot: the 2 jacks that overhang the board edge are
  **0.27 mm from the panel edge**.
- **Back-left lid pillar** follows an R7 arc inside the R8 outer corner, so
  it no longer breaks through the outer skin (the corner in the screenshot).
- **Pod lid boss** (it used to stand alone about 3 mm from the curved wall,
  leaving a 31 mm-deep slot no cutter can reach) is now Ø9 at
  (90.1, 141.9) and merges 1 mm into the R20 sweep wall, with R3 / R2
  junction rounds. The lid hole moved with it and keeps about 1 mm of flat.
- **Pillar outer corners R3** (chin × 2, back-right), so no square corners
  stick into the cavity.
- **Back-left lid screw = one Ø9 round pillar** on the corner diagonal at
  (6.09, 183.91). It merges about 1 mm into both walls and the inside R6
  corner, stays inside the outer R8 skin (0.26 mm margin at the bottom
  round), and is 2 mm clear of the UNO PCB corner. It replaces the
  rectangle-plus-boss pair, which left a lobe. R2 junction rounds.
- **IMU fence removed** (it wasn't attached and wasn't needed). The IMU
  taps are now **M3** (the SparkFun Ø3.3 holes fit M3 more closely); the
  remaining rotation gets calibrated out at the T3.5 IMU check.
  Screws: 4 × M3 × 5 pan head.
- **UNO Q tap holes re-centred on the posts.** They had stayed 0.3 mm off
  after the UNO's x correction, which would have kept the screws from
  starting.
- **Sled cleanup (2026-12-15):**
  - The floor-radius notch is gone (it shaved 0.2 mm slivers off the foot
    and the lower camera bosses).
  - The plate runs full height with a 2.5 × 45° chamfer on its front-bottom
    edge to clear the R2 floor round. Where the chamfer passes through the
    foot it leaves a 0.5 mm step at the foot's end.
  - The foot ends flush with the plate.
  - Camera bosses are Ø4.6 and ToF bosses Ø3.9, so nothing pokes past the
    plate outline.
  - The foot is one plain block flush with the camera board face (x 106.1),
    top at z 6.8 (0.2 mm under the assumed Ø16 lens). The lower camera holes
    are tapped straight into it; the lower bosses are absorbed.
  - The standalone "Sensor Mount A - Sled" Fusion file is kept identical to
    the sled in the A enclosure (checked by volume and face count).
- **Camera fit (with the ASSUMED envelope):**
  - No collisions.
  - Lens in its Ø17 window: 0.5 mm all round.
  - Board top to lid: 6.0 mm. Board bottom to floor: 1.0 mm.
  - Camera to ToF: 3.5 mm. Lens to foot: 0.2 mm.
  - The FFC must leave the camera's **top** edge; there is no room below.
  - Measure before machining: board size, hole pitch (21 × 20 assumed),
    lens Ø and length, and lens offset from the board centre.
- **Sled** is one solid (1 body, 1 lump). It machines from one 6061 block
  in 2 setups: the back face (plate, bosses, foot top, apertures, M2 taps)
  and the underside (foot M3 taps, floor-radius notch). The thin part is
  the 2 mm × 26 mm plate carrying 8 mm bosses: OK for a shop; mention it
  when quoting.
- **Lid corners re-matched:** the lid's corner and top-edge fillets had
  dropped out when the lip was removed. They are rebuilt, and the lid now
  matches the shell at all 6 corners (R4.5 / R5 / R8 / R20) with the R1.2
  top round.
- **Checks** now include the UNO Q's 128 parts. The earlier checks skipped
  them because the UNO model was hidden. Result: only the PCB-on-standoff
  contact. Shell ≈ 253 g, lid ≈ 63 g, sled ≈ 6.5 g.

## Threads, knurl, fasteners (added 2026-12-12)

All threads are modelled as Fusion cosmetic threads (ISO metric, 6H), tapped
directly into the 6061.

- **Palm knurl:** diamond crosshatch, 90° V grooves at ±45°, 2.0 mm pitch,
  0.45 mm deep, over a 63 × 100 mm patch on the back under the screen
  (x 10–73, y 10–110, R5 corners). Flat-topped diamonds, so no sharp
  points. The floor keeps 1.55 mm. It is modelled as real geometry so
  instant-quote engines see it, which makes the STEP files about 10 MB.
  Rough guess, not a quote: 5–10 min of extra machine time per part.
- **IMU bosses raised to 5 mm** (`ImuBossH`). The M2.5 tap holes now stop
  at the floor top, so the knurl runs straight across with the full floor
  under it.
- **UNO Q:** the Ø2.8 locating pins are gone. The four standoffs are tapped
  M3 (8 drill, 6 thread). Screw the UNO Q down before plugging in the Media
  Carrier on top.
- **Lid:** boss pilots are now M3 tap drills (Ø2.5, 12 drill, 8 thread). The
  bezel counterbores became 90° countersinks (Ø6.4), so flat heads sit flush
  and centre the lid.

| Where | Fastener | Qty | Notes |
|---|---|---|---|
| Lid → shell bosses | M3 × 8 countersunk socket, ISO 10642 | 5 | 3 at the back + 2 in the chin; 5.6 mm of thread engaged |
| UNO Q → standoffs | M3 × 6 pan head, ISO 7045/14583 (or DIN 7984 low head) | 4 | UNO holes are Ø3.2. Nylon washers optional. |
| IMU → bosses | M3 × 5 pan head | 4 | (A: changed from M2.5; the fence is gone) |
| A: sled → floor | M3 × 6 button head, ISO 7380 + M3 × 4 heat-set inserts | 2 | from below, outside the knurl |
| A: camera / ToF → sled | M2 × 6 / M2 × 4 self-tapping for plastic | 4 + 2 | |
| B: wall → standoffs | M2 × 5 / M2 × 4 countersunk, ISO 10642 | 4 + 2 | 10 mm / 3 mm M2 F-F hex standoffs |
| B: boards → standoffs | M2 × 4 / M2 × 3 pan head | 4 + 2 | The 3 mm ToF standoff only engages ~1.5 mm per side. M-F standoffs are better. |
| C: camera / ToF → cassette | M2 × 6 / M2 × 4 self-tapping for plastic | 4 + 2 | |

Direct-tapped 6061 is fine for a demo's assembly cycles. If the lid will
come off often, ask for Helicoil/Keensert inserts on the 3 lid bosses.

## Sensor mount options

| | A: Sled | B: Brass standoffs | C: Cassette |
|---|---|---|---|
| Parts | 1 printed sled (PETG/ABS) + 2× M3 heat-set inserts | 6× M2 F-F hex standoffs (4× 10 mm, 2× 3 mm) + 6× M2 flat heads + 6× M2 pan heads | 1 printed cassette |
| Shell machining added | 2× Ø3.4 holes in the floor | 6× Ø2.4 holes with 90° countersinks in the sensor wall (same setup as the windows) | **none** |
| Fasteners into the shell | 2× M3 button heads from below | 6 (visible on the sensor face) | 0: the bezel lip clamps it |
| Alignment to the windows | sled plate against the wall + foot screws | direct: holes machined with the windows | wall + the R3 inside corners |
| Service | remove 2 screws from the bottom | reach in from the open top | lift the lid, lift the cassette out |
| Cost | low | lowest (stock hardware, no print) | lowest machining; 1 print |
| Risk | printed bosses (M2 self-tapping) | screw heads on the face; all 6 holes depend on exact board hole patterns | needs the bezel on to hold; 0.2 mm locating gaps |

Exploded views: `C_cassette_2026-12-12/render_exploded_full.png`, and `render_pod*.png`
in `CAD/parts/sensor_mount/C_cassette_2026-12-12/`.

Recommendation for the demo build: **C**. It adds no shell features, so the
metal quote doesn't depend on the sensor boards. Iterate the cassette on the
K2 Pro until the boards line up, then decide. **B** is the cleanest
production answer once the hole patterns are measured.

## MEASURE before quoting metal (all are Fusion user parameters)

- `CamHoleDY` / `CamHoleDZ` (21 × 20): UC-609 hole pitch, **estimated from
  the photo**. The lens is assumed centred on the 25 × 24 board.
- `CamLensD` (16): M12 lens barrel diameter. The window is Ø17.
- IMU board: assumed 25.4 × 25.4 with Ø3.3 holes 2.54 from the edges
  (SparkFun 1 × 1 in standard). Check against the BMI270 board you have.
- `ToFHolePitch` (17.78): Pololu carrier hole pitch. The sensor is assumed
  centred on the carrier.
- The camera FFC exit edge and bend room (the sensor envelopes don't model
  the FFC).
- Note: the window/hole sketches use fixed numbers. Those parameters
  document the values; they don't drive the sketches yet.

## Cautions

- **Wi-Fi/BT:** an all-aluminium shell + bezel shields the UNO Q antenna;
  the floor slots are the intended RF path. Test before paying for metal:
  wrap the *printed* shell in aluminium tape, cut the 3 slots into the tape,
  and compare RSSI/throughput (`iw dev wlan0 link`, iperf3) for bare / taped
  / taped+slots, at 2.4 and 5 GHz. If the slots aren't enough, keep the
  bezel printed or plan an external antenna
  (`docs/hardware/INDUSTRIAL_DESIGN.md`, caution 1).
- 2 mm floor: holes only, no countersinks (A uses button heads for that
  reason).
- **8 mm chin (all metal files):** the outline is now 198 mm long
  (parameter `Chin`; the base sketch is anchored at its back-left corner,
  so the front edge moves to y −8). Two M3 bosses at (10, −3.5) and
  (73.1, −3.5) hold the lid's front edge. The old front ledge is now a
  2 × 16 mm rib between the chin and the screen bay, with R3 where it
  meets the walls. Shell ≈ 237 g, bezel ≈ 63 g.
