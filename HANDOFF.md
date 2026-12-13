# Rover 4×4: checkpoint 2026-12-06

Upload this zip at the start of a new session and say: "Continue the rover project from HANDOFF.md".
Everything final is in this bundle. The `tools/` folder can regenerate every board, page and spreadsheet.

## The owner's ground rules

- The electronics must be **"bullet proof"**: a mistake costs money and time. Every board gets an independent review by a separate agent before ordering, and the findings are fixed.
- **Do not redesign a board** unless the owner asks for it. Small moves after a review are fine.
- **Cost-sensitive.** The owner is in Slovenia (EU). Since July 2026, AliExpress parcels under €150 pay €3 duty per item type, so connectors and housings are bought at LCSC together with the JLCPCB order.
- The owner already has a ferrule crimper. JST crimping is planned with a PA-09 or SN-28B crimper.
- The owner mostly works from a phone. JLCPCB and LCSC pages and datasheets can't be fetched from the cloud; the owner sends screenshots instead.

## The system

**Drive and power**
- 4 × Robbo Hammer 350 W hub motors.
- 4 × ZS-X11H controllers.
- 48 V 13S e-bike pack "G70", 17.5 Ah (see Decisions below; the old 36 V plan is superseded).

**Main power path** (10 AWG): battery → MIDI 50 A (58 V) → isolator → 50 A/75 mV shunt (INA228) → contactor → BDB-1 J1 stud.
- BDB-1 J2 stud = battery minus.
- BDB-1 feeds each controller through a 15 A 58 V fuse.

**12 V and 5 V side**
- 12 V converter: 20–60 V in, 10 A out, non-isolated. Fed from BDB-1 J15 (F5 7.5 A, taken from the contactor's battery side through J3 and an inline 10 A 58 V fuse).
- Converter output goes by XT60 into PDB-1: Pololu power latch, E-stop loop for both coils, 8 fused high-side outputs, 5 V for the carrier.
- Carrier RCB-1 Rev 3: Waveshare ESP32-S3-ETH running firmware rover-fw2 (latest **2.12.0**; the owner's board runs 2.10.5 until he installs it) (env:rover, Rev 3 pin map, no PSRAM). It drives the controllers, panel, sensors, MCP23017 expanders and the INA228.

**Precharge**
- The MOSFET on BDB-1 with 2 × 22 Ω 5 W cement resistors.
- PRE comes from PDB-1 J11 + into BDB-1 J5.
- Firmware timing: 1.5 s precharge, 0.3 s overlap with the contactor.

**E-stop** (2NC)
- NC1 sits in the PDB-1 J3 coil loop: it cuts both the contactor and precharge in hardware.
- NC2 goes to carrier J7, so the ESP32 sees it.

**Diagrams:** see the Rover Electrical Schematic page. Sheet 1 is the block interconnect, sheet 2 the 42 V power path with BDB-1.

## Carrier RCB-1 Rev 3: bring-up result (2026-12-04) — READ FIRST

**Design error found: the J2 socket row (the ESP's IO20…IO33 side) is mirrored end to end.**
The real Waveshare ESP32-S3-ETH has IO20 at the RJ45 end of that row and IO33 at the far end
(see the board's silkscreen). Rev 3 was laid out Pico-style with IO33 at the RJ45 end.
The VBUS row (J1) and every GND pin are correct, which is why power, E-stop and USB worked.

Where the J2 signals really land (J2 position counted from the RJ45 end):

| J2 pos | Carrier net | Real ESP pin | Designed |
|---|---|---|---|
| 7 | PWM_FL_IN | IO45 (VDD_SPI strap; R1 pulls it low, fine) | IO38 |
| 9 / 10 / 11 | PWM_RL / FR / RR | IO42 / IO41 / IO40 | IO39 / 40 / 41 |
| 12 | PWR_OFF (J10) | IO39 | IO42 |
| 14 | BRK_L_IN | IO38 | IO45 |
| 15 | BRK_R_IN | **IO37 (PSRAM DQS)** | IO46 |
| 16 / 17 | SDA / SCL | **IO36 / IO35 (PSRAM)** | IO47 / IO48 |
| 1, 2, 4, 5, 6, 19, 20 | (unconnected) | IO20, IO19, IO48, IO47, IO46, IO34, IO33 | — |

Symptoms it caused: crashes in lwIP / cache errors with bit-7 memory corruption (carrier pull-ups and
the 74HCT245 input on the PSRAM lines), and all four I2C chips "missing" (firmware talked on IO47/48).
Long hunt: power, assembly, solder joints, 3.3 V, reset line were all measured and are fine.

**Fix in firmware, no board change:** 2.10.0 `env:rover` uses the real pins and runs without PSRAM.
Verified on the bench: console `pins` → all 17 carrier signals ok; I2C finds 0x20, 0x21, 0x48, 0x49;
no crashes in the bench runs so far (a longer soak test is still to do). Without PSRAM: no crash recording, short console history, no GNSS track. Driving is unaffected.

**Builds** (a wrong build drives motor/brake lines from wrong pins; check the boot "Pin map" line):

| Board | Build |
|---|---|
| Rev 3 as delivered | `env:rover` |
| Rev 3 with the optional PSRAM mod | `env:rover-rev3mod` |
| A carrier with J2 corrected | `env:rover-rev4` |

**Optional PSRAM mod** (owner decided: not now; kept here so it isn't lost). Picture: `docs/carrier-rev3-psram-mod.png`.
1. On the ESP, cut header pins IO35, IO36, IO37 flush with the plastic.
2. Under the carrier, 3 insulated wires between J2 socket pads (from the RJ45 end): 16→5 (SDA to IO47), 17→4 (SCL to IO48), 15→6 (brake R to IO46).
3. Install `env:rover-rev3mod` over USB; then `pins`, `i2c` and the J3–J6 output check before any motor.

**Rev 4 (only if a carrier is ever reordered):** reverse the J2 row; firmware `env:rover-rev4`.

**Bench tools in the firmware:** console `status off|on`, `i2c`, `i2c hold`, `pins`, `tests`, `wifi off|low|on`,
`eth off|on`; crash-loop safe start (3 early crashes → Wi-Fi/Ethernet off). With no PSRAM the web console
history is short; the boot I2C report is repeated after 8 s.

**Next bench step:** motor-output check (`docs/carrier-motor-outputs.png`): 5 V on J11, jumper J7 1–2
(E-stop released) and J12 1–4 (Standalone), web Arm, then measure J3–J6 B (pin 5), D (pin 4), P (pin 1).
Remove the jumpers after.

## Chassis and frame (2026-11/12)

- Aluminium extrusion frame from Motedis, ordered: 2040 side rails 550, 2040 cross members over the axles 270,
  2040 end pieces 310, 20x20 bumper 455, 20x20 270 ×3, 20x20 stubs 50 ×2; B-type slot 6, M5 rotate-in T-nuts.
  Wheelbase 400, track ~419.
- Axle clamps: 3D-printed for now (slow speeds). Owner's revised design: bore Ø15.8 split on the axle centre,
  6 mm keys; bolts M6×85 ×8, M6×45 ×4, M3×25 ×8. My simplified v2 clamp STEP files are in `mech/`.
- BOM sheet (owner fills the Status column): https://claude.ai/artifact/1186gKf1R6my1wanfciafw
  Still blank there: fastener-shop items (M6×85/×45, M6 nylocs and washers, M3×25, M5 button heads, M5 washers).
  Battery straps are marked "Not needed", but the pack still needs some restraint.

## Boards

| Board | Folder | Status |
|---|---|---|
| RCB-1 Rev 3 carrier, 110 × 100 | `boards/RCB-1_Rev3.zip` | Final, reviewed. JLCPCB quote €54.97 |
| PDB-1 Rev 1 power, 130 × 85 | `boards/PDB-1_Rev1.zip` | Final, reviewed. U1 moved for the real Mornsun K7805 body. Quote €67.90 |
| BDB-1 Rev 1 battery, 130 × 78 | `boards/BDB-1_Rev1.zip` | Final. Reviewed twice; findings fixed. Quote €39.69 (PCB 8.91 + PCBA 30.78) before Q1; Q1 changed from the JSMSEMI IRFR9120N clone (not in JLCPCB's library) to Infineon IRFR5410 C3018, same pinout |

**Ordering settings, all boards**
- 2 layers, 1.6 mm, **1 oz**, HASL lead-free, quantity 5.
- Economic PCBA, assemble 2.
- Use the BOM and CPL files **with through-hole parts**, so JLCPCB fits every part. They are in `jlcpcb_with_through_hole/` for RCB and PDB, and `jlcpcb/` for BDB.
- A copy of every BOM and CPL is in `jlc_tht/`.

**Remarks to paste into the order**
- PDB: "U1 (K7805-2000R3): pin 1 (Vin) in the square pad marked IN."
- BDB: "J1/J2 M5 studs: solder all four tabs fully on both sides, heavy copper. R5/R6 flat on the board."

**Order status at this checkpoint**
- **Ordered 2026-11-09.** One JLCPCB order with all three boards, each as 5 PCBs plus 2 assembled. The total was €177.52: merchandise €166.60, shipping €37.78, less €26.86 in coupons.
  - RCB €54.97, PDB €68.14, BDB €43.49.
  - The order was over €150, so the courier may charge import VAT on delivery. The buying plan estimates €45; delete that line if nothing is charged.
- **LCSC order** (connectors, crimp terminals, IDC sockets, XT60-F, spare K7805, 15 A and 2 A 58 V fuses): ordered, about €50. Its final amount may still change.
- **Still to buy:** the 7.5 A and 10 A 58 V MINI fuses (Farnell or RS), and an inline MINI fuse holder.
- **Next:** answer JLCPCB's placement-confirmation emails (DFM and parts placement), then bench bring-up when the boards arrive.


**Orders after 2026-11-09** (all booked in the buying plan; committed €824.38 at 2026-11-22)
- 11-16 Waveshare: ESP32-S3-ETH.
- 11-18 local shop: isolator 275 A (marked 32 V DC: switch only with the contactor open; studs probably M10), MIDI fuses 50 A x2 + 60 A, MIDI holder.
- 11-22 Temu: 24 + 22 AWG wire boxes (+ a second 24 AWG box), E-stop 19 mm 2NO+2NC, SN 58B ratchet crimper.
- 11-22 Amazon.de: JWDAWN SW80-12 contactor (test coil 11-20 ohm and 30 min heat; return before 15 Jan if it fails; coil has a built-in diode, + to PDB J10 CONT +), 20-60 V to 12 V 20 A converter (4 wires: check the blacks are common), shunt 50 A FL-2, OLED 0.96 in SSD1306 (replaces the 2.42 in plan), IMU set of 3, NTC B3950 x5, 10-way 1.27 mm ribbon.

**Decisions since the checkpoint**
- Main switch: a 1-0-2 switch on PDB J2 (pin 1 to common, positions 1 and 2 to pin 3) instead of the Pololu, which is too expensive with shipping. Needs a firmware "manual switch" mode (shutdown = safe state + "turn switch to 0"; low battery = safe state + buzzer reminder). Optional later: a small DIY latch add-on so the firmware can switch off again.
- Lugs for 10 AWG: SC6-8 on M8; SC6-6 with a DIN 9021 washer on the BDB M5 studs (no SC6-5 found).
- F5 and the J3 inline holder use the spare 15 A 58 V fuses until a 7.5 A / 10 A comes with another order.
- **Battery (2026-11-23): the owner's 48 V (13S) e-bike pack "G70" (17.5 Ah)**, previously on a Bafang 750 W, so its BMS handles at least ~25 A. The Tattu 6S was sold.
  - Hardware: remove D4 (SMCJ43A) on ONE battery board (repair shop, hot air; nothing goes back in). Keep the other board as a 36 V spare. Later, optionally, re-order a 48 V battery board: D4 = SMCJ58A (JLCPCB C438117), precharge 2 x 27-33 ohm.
  - At 54.6 V everything else is within rating; the ZS-X11H (60 V) is the tightest. Avoid hard braking downhill on a freshly full pack.
  - Firmware to do: cells = 13; an automatic max-duty limit so the 36 V motors never see more than ~33 V average (0.6 at 13S); a total current cap via the INA228 starting at 24 A; the "manual switch" power mode; optionally SSD1306 default (0.96 in OLED ordered).
  - Battery dock/base for the G70 still to buy (~20 EUR); bench test needs a current-limited lab supply 20-60 V.
- Chassis Rev 4 pending the owner's go: 600 mm track, shocks mounted at the axle end, heavier Baja springs, 40x20x2 box arms.

### JLCPCB CPL rotation rules (learned from the previews)

**By footprint**
- SOIC, MSOP, TSSOP: +270.
- SOT-23: +180.
- TO-252: +180, with the pad-bbox centroid.
- Through-hole parts use the centre of their pads as the centroid.

**By LCSC part**
| Rotation | Parts |
|---|---|
| +180 | C841114 (SMAJ10A, LGE); C131337 (PH); C157991 (XH5); C144395 (XH4); C157972 (XH8) |
| +270 | C3018 (IRFR5410 on BDB Q1, on top of the TO-252 +180, so CPL 0 at footprint 270; seen in the BDB preview); C98732 (XT60PW-M, plus offset (−1.7, −3.1) in the footprint frame); C5665 (2x5 box header); C3405 (2x10) |
| +90 | C2905423, C2897371, C49257 (sockets and headers) |
| 0 | C144397 (XH6); C144394 (XH3); C160315 (VH) |

**JST housings:** the two corner slots of the housing must be on the same side as the corner-notch marks on the KiCad silkscreen.

**Preview perspective:** JLCPCB's 3D preview has perspective, so tall parts near the board edge look shifted outward. Check with the 2D view.

### Substitutes in use

- Fuse holders: XFCN XF-508P-B-B C19727305, a Keystone 3568 clone with a 15 A rating.
- PDB U1: K7805-2000R3 from YLPTEC, C18212380.
- Switches: TS665CJ C393938.
- Screw terminals: Phoenix MKDS 1,5 C5183929, 17.5 A, max 2.5 mm² wire.

## Buying plan

`rover-bom-phased.xlsx` has a "When to buy" column and stage totals on the Summary sheet.

| Stage | Contents | Cost |
|---|---|---|
| Committed | Ordered or owned, including both orders of 2026-11-09 | €596 |
| 1 Now | Rest of the board order: import VAT if charged, plus the 7.5 A and 10 A fuses | €49 |
| 2 Bench test | Parts to power up and test the boards on the bench | €64 |
| 3 Build | Frame, battery, power path, wiring | €465 |
| 4 Later phases | Phases 2 and 3 | €474 |

Phase 1 parts come to about €1,173 (about €1,349 with contingency). All phases come to €1,647 (€1,894 with contingency).

The LCSC side order (housings, crimp terminals, IDC sockets, XT60-F, a spare K7805) is in `lcsc/`. Add 15 A ×6 (C207027) and 2 A ×2 (C3661386) 58 V fuses to it. Get the 7.5 A and 10 A 58 V MINI fuses from Farnell or RS.

## Pages (published, private to the owner)

- Rover Electrical Schematic: https://claude.ai/artifact/LWmtY11oJKYRXctw9v7XDF (copy in `pages/`; source in `tools/schem/`)
- Rover Boards: https://claude.ai/artifact/DE98ajb35XXAPzr273Xmjp (copy in `pages/`; source in `tools/site/`). It does not include BDB-1 yet.
- Rover Control Page: https://claude.ai/artifact/47KH43YHJamZtq3SVRi6qU
- Rover controller firmware spec: https://claude.ai/artifact/BN939AXvXC12PjU2DrCu4d
- Rover Chassis: https://claude.ai/artifact/2akfGnrMVUrnU4AHJuQorw

## Firmware

`firmware/rover-fw2.zip` is the git repo at 2.12.0 (unzip, `git log` for history). Ready binaries for Rev 3:
`firmware/rover-fw-2.12.0-usb-flash-at-0x0.bin` (USB, address 0x0) and `-web-update.bin` (web page Firmware tab).
Build with PlatformIO (pioarduino); `bash test/host/run_tests.sh` runs the PC tests (unit tests, then the protocol cross test and the client-against-simulator test). Older note from 2.5: Precharge timing is set by `PRECHARGE_MS` and `PRECHARGE_OVERLAP_MS` in `config.h`.

**Always give the owner both files** (web update and USB flash) for every release.

Recent firmware history: 2.10.2 output test table; 2.10.3 RAM headroom + low-point tracking; 2.10.4 "IMU lies chip side down"; 2.10.5 CR LF console, fresh I2C scan; 2.10.6 RAM low points name the web request; 2.11.0 brake fade-in by PWM on the brake pins (no brake and drive at the same time); **2.12.0 Pi link protocol v4** (see below). 2.10.4-2.12.0 are untested on hardware.

### Pi link (protocol v4, 2.12.0)

`docs/PROTOCOL.md` is the complete contract between the ESP32 and the Pi (also inside the repo). Velocity commands, 50 Hz telemetry with ESP32 odometry, IMU, compass, GNSS, inhibit/limit bits; CONFIG, EVENT, ACTION/ACK, NACK; per-session signing. Changing it: append fields only (the receivers accept longer packets), update `src/protocol.h`, `tools/rover_proto.py` (same field names), run `python3 tools/gen_protocol_tables.py` and `test/host/run_tests.sh`.

**The Pi software is built in a separate session** from `firmware/rover-pi-pack-2026-12-06.zip` (PI_HANDOFF.md, PROTOCOL.md, rover_link/proto/sim, tests). Protocol changes come back here.

The README's wiring section is updated for BDB-1; the code is unchanged.

The firmware cannot measure the motor-bus voltage, so precharge is on a timer. The BDB-1 README's first power-up step 5 checks that the bus reaches 90 % of battery voltage. A possible improvement: compare the INA228 current at the start and end of precharge.

## Ideas for later (owner, 2026-12-06)

- **Robot you can talk to:** Claude through the API as a "talking brain" on the onboard computer, with tools (go_to a named place, look = camera photo, status, stop, come back, light, beep, remember place) that give goals to Nav2. Never drives motors directly; the ESP32 safety stays in charge. Needs camera, mic/speaker, internet (home Wi-Fi or 4G).
- **Onboard computer:** the owner will use his **old Intel NUC (3rd/4th gen Core)** instead of a Pi 5 (saves about €200). To check: model number and input voltage (12-19 V or 19 V only) from the sticker and power brick; PDB "PI" output is 12 V behind a 5 A fuse (fine for a 15 W U-series NUC, about 25-30 W peak); RAM 8 GB, mSATA SSD, clean the fan.
- **Auto charging:** dock with the e-bike charger at the dock; sprung contacts on the rover; contacts dead until docked (dock energises only when it sees the rover's ID resistor; diode or relay on the rover side); ESP32 detects the dock through a divider on J19, a "charging" inhibit, no charging below 0 °C or when hot, new protocol fields appended; Nav2 opennav_docking for the final approach (LiDAR V-shape or AprilTag). Need first: does the G70 pack have a separate charge socket (photo of connectors and charger label).

## Open items, in order (2026-12-06)

1. Owner: run sheets 2 (PDB-1) and 3 (BDB-1) of Claude Sheets "Bench checks: carrier inputs, PDB-1, BDB-1" (sheet 1 carrier inputs passed), say "done"; read the sheet before answering (he edits it).
2. Owner: install **2.12.0**, leave it on for a day, send Debug › System memory (lowest RAM was 22.9 KB on 2.10.5 after 27 h; 2.12.0 uses about 2.3 KB more static RAM and sends 50 telemetry packets/s). Then `rover_link.py monitor` / `why` from a PC or the Pi.
3. Control loop: 30 late cycles in 27 h, worst 67 ms with 3 ms work = probably internal-flash log erases stalling the CPU. Offered: no flash log writes while armed (buffer in RAM, write when disarmed or to SD). Not done yet; owner hasn't answered.
4. GY-521: right-angle header, chip down, VCC to J17 pin 1; settings "IMU lies chip side down" on, "IMU mounting" as fitted; check roll/pitch within ±3°.
5. First motor test (one controller, wheel off the ground): pulses per turn → `ppr`, top speed → `maxPps`, brake fade-in behaviour (set brakeRampS = 0 if the ZS-X11H brake input dislikes 1 kHz PWM), accel/decel; then speed control on.
6. BDB with the 48 V pack: remove D4 (SMCJ43A, below the J1 stud) and mark the board "48V - no D4"; optional SMCJ58A later.
7. Fuses to buy: PDB 32 V mini 7.5 A ×1 (F1, now 15 A), 5 A ×5, 2 A ×3. BDB: 58 V 0997 7.5 A for F5. Inline MINI fuse holder (≥1.5 mm², 2.5 mm² better) for the J3 wire at the contactor end, with a spare 15 A 58 V fuse until a 10 A comes; owner first thought it unnecessary, was told why (1.5 mm² wire otherwise only behind the 50 A MIDI), asked if Bartog has them (likely: "držalo za mini varovalko s kablom").
8. Enclosure: owner considers Merkur's EC Doze 460×380×120 IP56 smooth-wall box (€46.89). Advised: fits all boards in about a third of the floor; mounting plate, cable glands (all from the sides/bottom), breather vent, controllers along the bottom wall with motor glands below them. Offered an exact plate layout with drill positions once he gives the frame area.
9. LiDAR: **LDRobot STL-27L, D800 kit, ordered** 2026-12-06 (OpenELAB, about €116). USB to the Pi (power and data); the PDB LiDAR output stays free.
10. Later: J10 to GNSS mode when the Matek module is connected; PSRAM mod optional.

Declined by the owner: hill assist; the €400 36 V battery (stays on the 48 V G70 pack with the 36 V cap in firmware).

Older list from 2026-11-09:

1. The owner uploads the final files for all three boards and sends screenshots. Check the BOM matching, the placement preview (rotations, polarity) and the quotes before paying.
2. Place the LCSC order (connectors and 58 V fuses) together with JLCPCB.
3. Optional: add BDB-1 to the Rover Boards page (images, ordering and wiring), like PDB-1.
4. Bench bring-up when the boards arrive, following each board README's "First power-up".
5. In the rover, measure the controllers' idle current and the bus voltage at the end of precharge (BDB-1 README step 5).

## Rebuilding (tools/)

Requires KiCad 7 with the pcbnew Python module, kicad-cli, Python 3 with numpy and Pillow, Node with Playwright, and LibreOffice (for recalculating the xlsx).

- **A board.** In `tools/<pcb|pdb|bdb>/`:
  1. Compile `libastar.so` from `astar.c`: `gcc -O2 -shared -fPIC -o libastar.so astar.c`.
  2. Run `bash pipeline.sh`. This runs mkboard → router → gnd → apply → drc.
  3. Run `python3 export.py`. Then, in `tools/`, run `python3 export_tht.py <dir> <board>_routed.kicad_pcb <PREFIX>` to get the BOM and CPL with through-hole parts.
  4. `design.py` in each folder holds every part, net, position, zone and LCSC number.
- **Renders:** `tools/real/render.py <board.kicad_pcb> <name> <W> <H>`.
- **Schematic page:** `tools/schem/build.py`. The system sheets are in `sys_sheets.py`, the board sheets in `pdb_sch.py` and `rcb_sch.py`.
- **Boards page:** `tools/site/build.py`.
- **Buying plan:** `tools/bom2/make.py` writes the spreadsheet (phase sheets, 'All parts' table, 'By status' summary). Then `python3 tools/bom2/pivot_uno.py <in.xlsx> <out.xlsx>` recalculates it in LibreOffice and adds the 'Pivot' sheet.
- **Path fixes:** `rebuild_all.sh` and `repack2.sh` use the old session's absolute paths. Set `S=` to the new `tools/` folder.
