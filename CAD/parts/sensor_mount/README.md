# Sensor mount (camera + ToF)

Holds the IMX219 camera (Arducam B0183/B0394, Pi Camera v2 format) and the
Pololu #3419 VL53L8CX behind the 5" enclosure's sensor windows (lens window at
y 172, z 15; ToF at y 151, z 15, assembly frame).

| Rev | Date | Status | What it is | Files |
|---|---|---|---|---|
| **A2** | 2026-12-27 | **current** | A1 with the camera holes on the real Pi v2 pattern, 21 × 12.5. Board mounts connector-down. | `A2_sled_2026-12-27/`: 6061 STEP, print STL, thread drawing, generator scripts |
| A1 | 2026-12-15 | superseded: wrong camera pattern | Option A sled, `release_A` (PCBWay quote set). Camera holes 21 × 20, estimated from a photo. | `A1_sled_2026-12-15/` |
| A0 | 2026-12-14 | superseded | Pre-release A sled export (machined + print STEP, print STL), renders | `A0_sled_2026-12-14/` |
| B | 2026-12-12 | frozen alternative | Brass standoffs through the sensor wall. Built on the same estimated camera parameters; check before reuse. | `B_standoffs_2026-12-12/` |
| C | 2026-12-12 | frozen alternative | Printed cassette held by the bezel. Same estimated camera parameters; check before reuse. | `C_cassette_2026-12-12/` |

Used by: the 5" metal enclosure option A (`CAD/enclosure_5in_fusion/` on
`claude/trigger-imu-shell`, moving to `CAD/assemblies/enclosure_5in_metal/`).

**Quote and print from A2 only.** The A1 STEP and drawing in `release_A` put
S1–S4 at 21 × 20 and will not take the camera.
