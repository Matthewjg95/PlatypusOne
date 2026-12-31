# Shell (5" enclosure)

| Rev | Date | Status | What it is | Files |
|---|---|---|---|---|
| **A1** | 2026-12-15 | **current** | Option A metal shell, 118.1 × 198 × 33, 6061 with palm knurl (PCBWay quote set) | `A1_sled_2026-12-15/`: 6061 STEP, print STL, thread drawing, generator script |
| A1-R2a | 2026-12-16 | cost-down option, not chosen | A1 without the knurl | `A1-R2a_no_knurl_2026-12-16/` |
| A1-R2b | 2026-12-16 | cost-down option, not chosen | A1 without the knurl, bottom edge R4 → R2 | `A1-R2b_no_knurl_R2_bottom_2026-12-16/` |
| A0 | 2026-12-14 | superseded | Pre-release A export | `A0_sled_2026-12-14/` |
| base | 2026-12-12 | frozen | Metal shell without a sensor mount | `base_2026-12-12/` |
| B | 2026-12-12 | frozen alternative | Shell for the brass-standoff mount | `B_standoffs_2026-12-12/` |
| C | 2026-12-12 | frozen alternative | Shell for the printed cassette | `C_cassette_2026-12-12/` |
| P1 | 2026-12-12 | prototype, printed | Milestone 1 shell, 118.1 × 190 × 33 | `P1_M1_2026-12-12/` |

What drives the shell's price, and the two cheaper options: [COST_DOWN_R2.md](COST_DOWN_R2.md).

`A1_sled_2026-12-15/make_drawing_shell.py` writes the drawings for A1, A1-R2a
and A1-R2b (needs PyMuPDF).

Used by: [`assemblies/enclosure_5in_metal/`](../../assemblies/enclosure_5in_metal/README.md),
[`assemblies/enclosure_5in_M1/`](../../assemblies/enclosure_5in_M1/README.md) (P1).
