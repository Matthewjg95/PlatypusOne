# Session knowledge

Notes recovered from Claude Code sessions between Aug 30 and Dec 16, 2026, captured so they aren't lost in chat history. Items marked **(unconfirmed)** need Matthew's check. Each item names the session it came from.

Much of the newest work sits on open, unmerged branches and PRs (#35, #42 tag, #48, #49, #55, #59, #61, #62, #64). Those are pointed to here rather than copied.

## Firmware, software and dev workflow

### Where the work lives (read first)

- `main` (tip d64eef9, Nov 22, 2026) is far behind. Most software written since early October exists only on unmerged branches. On Nov 22, PR #61 (`claude/fervent-ptolemy-yx6ers`, integration) and PR #62 (`claude/simplify-2026-11`, cleanup) were left open. The cleanup turned 44 old branches into `archive/*` tags and cut the branch count from 49 to 13, with an index in `ARCHIVE.md` on the simplify branch. Matthew's aim: "I want to simplify not forget". _Source: "PlatypusOne LED matrix firmware" session, Nov 22, 2026_
- The newest work is on `claude/trigger-imu-shell` (remote tip 0bdef14, Dec 15). Session metadata from Dec 15 shows the PC worktree on that branch as dirty, with 2 commits unpushed (head 801a555). But 801a555 is already the parent of the remote tip, so the count may be stale. **(unconfirmed: check `git status` on the PC.)** _Source: "PlatypusOne LED matrix firmware" session, Dec 15, 2026_
- The Qwiic `D2` direct-wired trigger firmware exists only in a local `git stash` on the PC (see Trigger). _Source: "PlatypusOne LED matrix firmware" session, Nov 22, 2026_
- The CSI camera bring-up record is only on the archived tag `archive/claude/csi-bench` (7082685, PR #42, never merged): `docs/hardware/CSI_CAMERA_BENCH.md` and `tools/csi_bench/`. _Source: "PlatypusOne LED matrix firmware" session, Oct 4, 2026_
- `docs/COMMANDS.md` and the kiosk reliability fixes are only on `claude/no-fastener-assumption` (PR #35, a98664b). _Source: "PlatypusOne LED matrix firmware" session, Oct 4, 2026_

### Toolchain and CI gotchas

- Matthew's PC has no WSL, so the GitHub Linux/GCC CI job is the only Linux build check apart from the board itself. _Source: "PlatypusOne setup and migration" session, Sep 2, 2026_
- GCC rejects a `= {}` / `= Config()` default argument for a nested aggregate whose members have default initialisers; MSVC accepts it. The fix was delegating constructors in `UnoQBoard` and `FakeCamera`. The same Linux job also caught a latent wrong include in `tools/engineering_scout_capture/main.cpp`; it should be `"v4l2/V4l2Camera.hpp"`. Both fixes are on main. _Source: "PlatypusOne setup and migration" session, Sep 2, 2026_
- A force-push can confuse the format-diff step's base SHA. Rerunning the job fixed it. _Source: "PlatypusOne setup and migration" session, Sep 2, 2026_
- clang-format must match CI's pinned 18.1.8 (`pip install clang-format==18.1.8`). A newer local version produced 9–22 violations per PR on the Oct 27 stack. _Source: "PlatypusOne LED matrix firmware" session, Oct 27, 2026_
- MSBuild fails on long paths from deep worktrees. The workaround was a short build directory near the repo root. _Source: "PlatypusOne LED matrix firmware" session, Oct 27, 2026_
- Windows PowerShell 5.1 rejects `&&`. `scp` failed when run from `C:\WINDOWS\system32`; run `cd ~` first. _Source: "PlatypusOne LED matrix firmware" session, Oct 4, 2026_

### UNO Q bring-up and dev workflow

- Claude's insight on Sep 1: the UNO Q's Linux side is Debian with GCC, so the first executable needs no cross-compile. Clone the repo on the board and run the host CMake build there. Main's `TEST_CHECKLISTS.md` only says "Cross-compile (or on-device build)". _Source: "PlatypusOne setup and migration" session, Sep 1, 2026_
- First on-device command list (Sep 2, planned, run later):
  ```
  cmake -B build -DCMAKE_BUILD_TYPE=Release -DPLATYPUS_TARGET_HOST=ON -DPLATYPUS_BUILD_TESTS=ON -DPLATYPUS_BUILD_APPS=ON
  ctest
  engineering_scout_capture --device /dev/video0 --list
  platypus_launcher --board unoq --display-link /dev/ttyACM0
  ```
  At the time it was blocked by the USB topology question: which end is CDC host between the UNO Q and the Tab5, with `/dev/ttyACM0` only assumed. _Source: "PlatypusOne setup and migration" session, Sep 2, 2026_
- MCU flashing gotchas:
  - A board-side compile failed with no library index. The fix was `arduino-cli lib update-index`; the ToF README only lists `core update-index`.
  - The old `/opt/openocd` `arduino-flash.sh` writes at the wrong offset for core `arduino:zephyr` 1.0.0. The board was flashed by calling openocd directly with `flash_sketch.cfg` and `openocd_gpiod.cfg`.
  - The ToF README says its upload commands "were not executed".

  _Source: "PlatypusOne LED matrix firmware" session, Oct 27, 2026_
- A message about a missing GMU at boot is harmless, because the Adreno 702 has no GMU. _Source: "PlatypusOne LED matrix firmware" session, Oct 4, 2026_
- Board-local helpers, none of them in the repo:
  - `~/bin/flash-mcu` restores the known-good ToF firmware after a hash check.
  - `~/known-good/` holds a known-good kiosk build.
  - `~/bin/kiosk-shell` runs the kiosk in shell mode as the user, because the systemd service lacks `--shell`.
  - `~/OFFLINE_TODO.md` is copied in the PC's `Documents\PlatypusOne-board-backup\`.

  STATUS.md on the simplify branch mentions only `flash-mcu` and `OFFLINE_TODO.md`. _Source: "PlatypusOne LED matrix firmware" session, Oct 30 and Nov 22, 2026_
- Offline access: when no known Wi-Fi is found for 2 minutes, the board starts its own fallback access point (board at 10.42.0.1), and gives up after 15 minutes idle. The laptop has a saved Windows Wi-Fi profile for it, set to never auto-join, plus an `ssh unoq-ap` alias. Not documented in the repo before this file. _Source: "PlatypusOne LED matrix firmware" session, Oct 30, 2026_
- Pending sudo edit to the kiosk service: add `--shell`, and stop forcing USB-C into host mode (see Board reliability). _Source: "PlatypusOne LED matrix firmware" session, Nov 22, 2026_

### Board reliability

- Board reboots line up with the kiosk switching USB-C to host mode while the board is powered from the PC. Advice: power through the hub. **(unconfirmed: correlation only.)** _Source: "PlatypusOne LED matrix firmware" session, Oct 4, 2026_
- After a power loss, the board's git repo had empty object files. Repair steps:
  1. Reset the branch to the last good commit (2ce30f7).
  2. Move the empty objects aside; they are kept on the board in `~/git-empty-objects-2026-10-04`.
  3. Refetch.

  _Source: "PlatypusOne LED matrix firmware" session, Oct 4, 2026_
- Board backups on the PC (not in git): `Documents\PlatypusOne-board-backup\2026-10-04` (55 captures, 9 sessions) and `\2026-10-09-csi`. _Source: "PlatypusOne LED matrix firmware" session, Oct 4, 2026_

### CSI camera (IMX219) and capture pipeline

- The full bring-up record is on the unmerged tag `archive/claude/csi-bench` (PR #42). It covers:
  - the overlay reset-gpios fix
  - CAMERA0 jamming CCI bus 0, so use CAMERA1
  - a boot-time probe race, handled by a rebind service
  - CMA at 32 MB limiting the software ISP to 1280×720, hence the raw `media-ctl` path
  - no lens control on the B0393
  - the B0394 lens being staked

  _Source: "PlatypusOne LED matrix firmware" session, Oct 4, 2026_
- The kiosk reads raw SRGGB10 packed (1640×1232, 2056 bytes per line) and bins 2×2 to 820×616. _Source: "PlatypusOne LED matrix firmware" session, Oct 27, 2026_
- The washed-out live preview came from the exposure ceiling, not the kernel. VBLANK and digital-gain control plus an auto-exposure hunting fix (commits a008fd9 and c0bcb4f) are on `claude/csi-camera` (PR #48) and its stack. _Source: "PlatypusOne LED matrix firmware" session, Oct 27, 2026_
- Matthew asked for every capture to be saved, even poor ones, for analysis. Weak captures get `best_effort_*` claims, and each one stores `raw.raw10` plus `raw.json`. The sharpness metric moved from p99 Sobel (it read 0) to the mean of the top 0.2 %. All of this is on `claude/best-effort-capture` (PR #55). _Source: "PlatypusOne LED matrix firmware" session, Oct 27, 2026_
- Every capture carries the latest ToF frame (`tof.json`, `tof_*` claims). Pairing rejects frames older than 1.5 s. On Nov 22, scan-0122 had 62 of 64 zones valid and a 96 ms old frame. The ToF-to-camera orientation hand test is still pending. _Source: "PlatypusOne LED matrix firmware" session, Oct 27 and Nov 22, 2026_
- Kiosk fixes on PR #35 only:
  - retry a late touchscreen
  - show a NO CAMERA state
  - remove a boot ordering cycle
  - keep `install.sh` in sync
  - make `platypus-mode` enable the kiosk before changing the target

  _Source: "PlatypusOne LED matrix firmware" session, Oct 4, 2026_
- Open UI bug: on the portrait 480×800 screen, the result card and session summary overlap (fix status unknown). _Source: "PlatypusOne dev to-do" session, Nov 9, 2026_

### Scout measurement: ideas and next steps

- Next steps listed on Oct 1:
  - on-device square-corner tilt correction (~half a day)
  - thread pitch measured on the board from the edge period (11.10 px period seen; ~half a day)
  - shadow exclusion; gray levels seen: screw ~20–50, shadow ~60–100, paper ~110–130
  - height and parallax correction using the ToF

  _Source: "PlatypusOne LED matrix firmware" session, Oct 1, 2026_
- Matthew's "operator truths" idea: the operator enters one caliper value, which is used to correct or score the other dimensions. It is stored as operator-supplied and never reported as measured. Thread pitch could serve as a built-in ruler. Not on any branch. _Source: "PlatypusOne LED matrix firmware" session, Oct 1, 2026_
- From above at ±0.5 mm, 1/4" and M6 can't be told apart, so report "1/4-20 UNC or M6". Specular glints were being counted as holes ("45 holes"); fixed. _Source: "PlatypusOne LED matrix firmware" session, Oct 1, 2026_

### ToF (VL53L8CX) firmware

- The firmware is on `claude/tof-unoq-direct` (PR #49) and was flashed to the board on Oct 18. It uses the `$TOF,...*CCCC` line protocol with CRC-16/CCITT-FALSE, served through the Bridge Monitor at TCP 127.0.0.1:7500. That endpoint takes one client, so the ToF logger and the kiosk depth view can't run at the same time. _Source: "PlatypusOne LED matrix firmware" session, Oct 27, 2026_
- If the ToF is stuck half-booted after a failed firmware upload, unplug USB-C for 10 s. Flashing the MCU does not power-cycle the Qwiic port. _Source: "PlatypusOne LED matrix firmware" session, Nov 22, 2026_

### Qwiic bus, IMU and trigger

- The UNO Q has one Qwiic port (Wire1 / I2C4). Each SparkFun board adds 2.2 kΩ pull-ups; three sets in parallel give about 730 Ω, which Claude judged too strong for 400 kHz, so it advised cutting the extra jumpers. The chain order is in `docs/hardware/tof_unoq/TRIGGER_IMU.md` (on the integration and simplify branches). Matthew then chose to plug the modules in unmodified for now. _Source: "PlatypusOne dev to-do" session, Nov 22, 2026_
- The BMI270 needs Bosch's 8 KB config uploaded on every power-up. The Qwiic Button's click flags are cleared by writing the status register back. These prep notes are on issue #50. _Source: "PlatypusOne LED matrix firmware" session, Oct 27, 2026_
- The trigger/IMU firmware was built in PRs #58 (firmware) and #59 (Linux):
  - it polls the trigger at ~50 Hz plus the has-been-clicked flag
  - an `I2CHZ 100` command sets the bus speed
  - a double press counts as one capture
  - IMU tilt is reported on the IMU board's own axes until a bench mapping is done

  _Source: "PlatypusOne LED matrix firmware" session, Oct 30, 2026_
- Bench results (Matthew, Nov 22):
  - A UNO Q → BMI270 → Pololu ToF chain is clean, with pull-ups uncut: startup 1.93 s, 0 retries, 5 Hz.
  - The Qwiic Button (BOB-15931, ATtiny84, 0x6F) works alone: TRIGGER_OK, id 93, firmware 1.3, 10 ms debounce.
  - Sharing the bus, the button jams it at both 400 and 100 kHz, from a clean power-up. A bus scan took 56 s, against 4 ms on an empty bus. SparkFun's documentation confirms mid-byte clock stretching.

  _Source: "PlatypusOne LED matrix firmware" session, Nov 22, 2026_
- Claude proposed wiring the Omron D2F-01L directly (COM → GND, NO → D2) with the internal pull-up and debouncing in firmware. Matthew said "hold on that, lets proceed without the buttonboard for now". The D2 firmware is parked in a local stash. _Source: "PlatypusOne LED matrix firmware" session, Nov 22, 2026_
- The BMI270 doesn't ACK its soft reset, and the driver was sending it 3 times. It now sends it once and re-checks the chip ID (0x24) (commit 91e65e8, firmware 0.2.1, simplify branch only). _Source: "PlatypusOne LED matrix firmware" session, Nov 22, 2026_
- Devices on the chain drop out intermittently (0x68, 0x29, or none). The suspect is the new Qwiic cable. Next step: a continuity beep test with the Fluke while flexing the cable. **(unconfirmed: cause not yet found.)** _Source: "PlatypusOne LED matrix firmware" session, Nov 22, 2026_

### Power and battery (software-facing)

- Measured by Matthew, Nov 22: kiosk, camera and ToF running draw 5.03 V × 0.46 A = 2.27 W. This is in the simplify branch's bench log. Still to measure: boot peak, depth view, full brightness, idle. _Source: "PlatypusOne dev to-do" and "PlatypusOne LED matrix firmware" sessions, Nov 22, 2026_
- Battery shortlist (Claude's suggestion, nothing chosen):
  - feed 5 V into the UNO Q's `5V_SYS` pin, which accepts 5 V up to 3 A and is diode-OR'd with USB-C per the datasheet
  - DFRobot DFR0446 (MP2636) charger/boost
  - Keystone 1042 18650 holder
  - optional SparkFun 20680 fuel gauge
  - estimated runtime ~4.5 h

  Open question: does the board reset when the charger is unplugged? Check with a scope. _Source: "PlatypusOne LED matrix firmware" session, Nov 22, 2026_

### Hardware measurements (for dedupe)

- Matthew measured on Oct 30:
  - UNO Q + carrier: 23.8 mm at the highest point
  - UNO Q board to tallest header: ~8.86 mm
  - camera board: 1.04 mm thick; ToF board: 0.96 mm
  - a 2.0 mm slot printed at 1.9 mm, so design slots at 1.3 mm (camera) and 1.2 mm (ToF)

  The first two are already in `CAD/enclosure_5in_fusion/README.md` on `claude/trigger-imu-shell`. _Source: "PlatypusOne LED matrix firmware" session, Oct 30, 2026_
- Matthew measured the OV5640 board at 35.90 × 22.83 mm. _Source: "PlatypusOne LED matrix firmware" session, Oct 1, 2026_

### Decisions and open questions

- Matthew decided on Nov 22 to stay with the 5" screen and focus on portability, fabrication and raw debugging. This replaces his Oct 27 "keep the 4"" choice, which had needed a 2-wire 5 V/GND jumper from the Media Carrier header. Still open: camera choice (B0394?), PCB scope, enclosure process (issue #60). _Source: "PlatypusOne LED matrix firmware" session, Oct 27 and Nov 22, 2026_
- The plan is in issue #60, with a Dec 17 target and a Dec 20 deadline. _Source: "PlatypusOne dev to-do" session, Nov 9, 2026_
- Undecided: the DreamLab videos sit untracked in `docs/media` on the PC (raw ~700 MB, edits 60–96 MB). The question is whether to commit the covers and ignore the videos. _Source: "PlatypusOne LED matrix firmware" session, Oct 4, 2026_

## Hardware: enclosure, CAD, sensors and fixtures

Most of the 5" enclosure work is already written up in `CAD/enclosure_5in_fusion/README.md` and `CAD/enclosure_5in_fusion/release_A/README.md` on branch `claude/trigger-imu-shell` (PR #59, open and stacked, not merged). The Rev A PCB docs are in `hardware/pcb/` on main. This section covers only what the chats established that neither place records.

### Demo enclosure: constraints and measurements

- **Dec 20 demo build (Matthew, Dec 4):** keep the 5" screen. The enclosure was needed fast because his printing capacity was down. The build has no internal battery and no trigger. Parts: UGREEN USB hub, UNO Q, ToF, camera, screen, and the BMI270 IMU if it works.
  _Source: "5\" enclosure redesign constraints" session, Dec 4, 2026_
- **Working rule (Matthew, Dec 4):** "stop redesigning the whole enclosure, we need to take this step at a time." After this, each Fusion change was proposed and applied one step at a time. The OpenSCAD set in `CAD/enclosure_5in_demo/` was kept as a reference only.
  _Source: "5\" enclosure redesign constraints" session, Dec 4, 2026_
- **Waveshare 5" panel, measured by Matthew:** outline 121 × 77 mm, 14.95 mm thick. Looking at it with the large screen outline facing down, the cable comes out the back left side, straight down. The Fusion README on the branch uses the 121 mm length. `CAD/enclosure_5in_demo/README.md` still shows the datasheet guess (129 × 72.8 mm, `DISP_T` 10.6), and `docs/hardware/BOM.md` row 4a still says "Panel CAD TBD".
  _Source: "Fusion connection" session, Dec 4, 2026_
- **Whether 14.95 mm is the panel's edge thickness or only its tallest part on the back (unconfirmed):** Claude modelled the posts on the assumption that the whole edge is 14.95 mm thick, and asked Matthew to confirm. No answer is recorded.
  _Source: "Fusion connection" session, Dec 4, 2026_
- **Old printed shell, measured by Matthew:** the ToF board sat 7.08 mm and the camera board 6.2 mm below the top surface in their slots. The old screen bay measured 63.70 mm between rails. Claude traced that to a 66.1 mm rectangle with 1.2 mm rails, which a 77 mm panel can't fit, so the bay was replaced.
  _Source: "Fusion connection" session, Dec 4, 2026_

### Sensor slot damage and its lesson

- **Slots broke edge capacitors (Matthew, Dec 4):** the 2.5 mm deep sensor slots knocked a capacitor off the camera board (UC-609 Rev.E, bottom right, near the "103" resistors) and lifted and cracked one on the bottom edge of the ToF board.
  - Claude's design lesson: slot depth must be less than the part-free strip along each board's bottom edge, which is only about 1 mm on these boards. The later prints use 1 mm grooves.
  - The part-free strip itself was never measured.
  _Source: "Fusion connection" session, Dec 4, 2026_
- **Repair advice (Claude):**
  - Before powering the ToF board, check VIN–GND and 3V3–GND with a meter for a near-0 Ω short. Remove the cracked capacitor if it shorts.
  - Test each board on its own. On the camera, look for banding or dropouts. On the ToF, look for I2C errors or jumpy readings.
  - If either board misbehaves, solder a 0.1–1 µF through-hole ceramic, or an 0805/1206 part, across the empty pads.
  - The outcome isn't recorded, so it's not known whether either board works (unconfirmed).
  _Source: "Fusion connection" session, Dec 4, 2026_

### Option A sled and release A: open points

- **Option choice:** on Dec 12 Claude recommended option C (cassette). On Dec 15 Matthew chose option A ("lets get the sled machined"), with printed iterations first.
  _Source: "Fusion connection" session, Dec 15, 2026_
- **Finish:** Matthew dropped bead blast and anodize: "we're just going with right off the presses". The parts are as machined and deburred.
  _Source: "Fusion connection" session, Dec 16, 2026_
- **Sled screw length conflicts (unconfirmed):**
  - The README fastener table lists M3 × 6 button heads into M3 × 4 heat-set inserts, which is the printed sled.
  - For the machined sled, Claude worked out that through the 2 mm floor into 3.5 mm of thread M3 × 5 fits and M3 × 6 would bottom out.
  - The table doesn't separate the printed and machined cases, and no length was confirmed.
  _Source: "Fusion connection" session, Dec 16, 2026_
- **S7/S8 alternative not chosen:** the drawings now call for a 140° point or flat-bottom drill on S7/S8, which is already in the release README. Claude also offered a shallower hole with about 3 mm of thread instead. Matthew never picked it.
  _Source: "Fusion connection" session, Dec 16, 2026_
- **Print material advice (Claude, Matthew's printer is a K2 Pro):**
  - PLA is a poor fit because it softens around 55–60 °C, the UNO Q runs warm in a closed box, and PLA creeps around self-tapping screws.
  - At home, print PETG for all three parts, or ASA for the shell if heat is a problem (closed chamber, brim).
  - Shell: 4–5 walls, 25–30 % gyroid infill.
  - Heat-set inserts go in at about 230 °C in PETG.
  - From a print service: MJF PA12 dyed black for the shell and sled, and SLA "UTR Imagine Black" for the lid. A black bezel stops light bleeding around the panel.
  - Keep the sled matte black around the ToF.
  - Part volumes: shell 93.7 cm³, lid 23.3 cm³, sled 2.4 cm³.
  - No order or print result is recorded.
  _Source: "Fusion connection" session, Dec 16, 2026_

### Fusion API and MCP workflow notes

- **Setup:**
  - Enable the server in Fusion under Preferences → General → API → Fusion MCP Server. It listens on 127.0.0.1:27182/mcp.
  - Register it as server `fusion` in the project's `.mcp.json`. A new Claude Code session is needed to pick it up.
  - The Claude Desktop Fusion extension isn't visible to Claude Code sessions.
  _Source: "5\" enclosure redesign constraints" session, Dec 4, 2026_
- **Problems hit in the sessions (Claude's notes):**
  - Scripts need `def run(_context: str)`.
  - Read-only calls are blocked while a Fusion dialog is open.
  - Long scripts time out on the MCP side while Fusion keeps running. Log to a file and poll it.
  - STEP and STL export silently skip the root-component body, which is the shell. The first vendor upload had no shell because of this. Export it from a temporary BRep copy placed in a component.
  - Interference checks skip hidden bodies, so the UNO Q was left out of checks until Dec 15. Include every body explicitly.
  - Suppress the knurl during edge scans and interference checks.
  - Suppressing a feature can cascade-suppress fillets in other components. The lid lost its fillets this way.
  - Sketches with literal coordinates don't follow moved parts. The UNO Q tap holes ended up 0.3 mm off.
  - `ThreadInfo.create` takes 6 arguments.
  - Cosmetic threads aren't carried in STEP, so threads go on the drawings.
  - The drawings are hand-written SVG converted to PDF with PyMuPDF.
  _Source: "Fusion connection" session, Dec 16, 2026_

### Ideas not built yet (Claude's suggestions, undecided)

- **Bolt-on printed grip** carrying the Omron D2F-01L trigger switch, and possibly the USB hub, which has no place now that the back is knurled.
- **Thermal pad** from the UNO Q processor to a raised floor pad, using the shell as a heatsink.
- **Cables:** model the Media Carrier cables and the FFC.
- **Wi-Fi foil test** on the printed shell. The README has the method.
- **Not in the hardware yet:** speaker, buttons and status LED.
- **Ergonomics:** rubber-feet pockets and a TPU grip pad.
  _Source: "Fusion connection" session, Dec 12, 2026_

### Earlier prototypes

- **First printed prototype, Matthew's notes (Oct 18):**
  - To stack the screen on top, remove the long black UNO Q connectors and snip the SMD headers.
  - The display corners don't fit the case's rounded corners and need an offset.
  - The ribbon cables and the battery still need placing.
  - He also noted caliper readings of 17.54 mm and 23.64 mm (unconfirmed: what they measure isn't stated).
  - Claude offered to record these on #33 or #41, and there was no answer.
  _Source: "Platypus One Rev A PCB engineering" session, Oct 18, 2026_
- **"Beef-up" industrial-design experiment (Sep 2–6):** superseded, and preserved at tag `archive/claude/platypus-one-fusion-0v6eiu` (Fusion script, STEP, README).
  - The original enclosure was 165.1 × 96.5 × 27.9 mm. The display plus UNO Q stack came out about 6 mm too tall for that.
  - Revision 3 grew to 35.9 mm with a mid-frame and a 90 × 60 × 10 battery.
  - Matthew's notes led to revision 4: closed back, no trigger peg, finger hook, splined grip.
  _Source: "Platypus One fusion design" session, Sep 6, 2026_

### ToF (Pololu #3419) bench status

- **Continuity readings not resolved:** on Oct 18 Matthew soldered the carrier, and Claude confirmed the board ID and wiring from photos. He then reported continuity "shorts" between GND and 5V/3V3 on the UNO Q, and between GND and VIN on Pololu J1.
  - Claude: these are probably capacitor-charging beeps or a powered board. Measure resistance with the board unpowered, and stop if it reads under about 10 Ω.
  - No result was ever reported. The session was still waiting on Nov 22 (unconfirmed).
  - The harness is about 20 cm, longer than the 8 cm Pololu advises.
  - Wiring and bench gates are in `docs/hardware/tof_unoq/` on PR #49 (open).
  _Source: "Platypus One Rev A PCB engineering" session, Nov 22, 2026_

### Bench fixtures (PR #64, open)

- **Where they are:** branch `claude/keen-johnson-ycilob` holds two fixtures under `hardware/fixtures/`. Neither has been printed or fitted.
- **Camera test block (`camera_test_bracket/`):**
  - Matthew asked for "no base, just like a block I can slide them in", which replaced a first tilting bracket.
  - Boards drop into 1.5 mm grooves. If a board is loose, reprint with `slot_t` 1.4. If it's tight, use 1.6.
  - It's sized to 25 × 24 × 1.0 mm from the Arducam B0394 drawing. No board has been measured.
  - Lifting a board out and back counts as a remount for calibration set B.
  _Source: "Camera module test bracket" session, Nov 25, 2026_
- **Press-fit lid (`enclosure_prototype_lid/`):** for the 116.1 × 190 × 33 "EnclosurePrototypeTall".
  - 1.6 mm lip, 4 mm deep, 0.3 mm clearance.
  - Display window 61.1 × 104.3 mm. The panel thickness of 7.9 mm is assumed from the 4" Waveshare drawing (unconfirmed).
  - Claude offered end stops because boards can still slide in the grooves.
  _Source: "Camera module test bracket" session, Nov 25, 2026_
