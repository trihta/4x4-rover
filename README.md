# 4x4 rover

A 4-wheel skid-steer rover built from hoverboard hub motors, an aluminium-extrusion frame
and three custom boards.

- **Drive:** four Robbo Hammer hub motors, each with a ZS-X11H controller.
- **Power:** 48 V 13S Hailong G70 pack.
- **Control:** ESP32-S3 controller on the RCB-1 carrier. It handles all motor control and
  safety.
- **Onboard computer:** planned for navigation and mapping, linked over Ethernet (UDP).

Owner: Tilen (Slovenia). Built with Claude.

## Start here

- **`HANDOFF.md`**: the full state of the project at the 2026-12-06 checkpoint (system,
  boards, bring-up results, firmware, open items). Read this first.
- **`docs/STATUS-2026-12-19.md`**: latest: axle clamps final and printing, bolts bought, layout of battery, box, LiDAR and mast decided.
- **`docs/IDEAS-LATER.md`**: ideas agreed for later: braked trailer, 5G remote driving, sidewalk use, cargo rack, computer compartment, printed protection, fuse checks.
- Deck pylons: [mech/pylon-v4](mech/pylon-v4/) · GPS mast: [mech/gps-mast-v1](mech/gps-mast-v1/)
- **`docs/STATUS-2026-12-13.md`**: what happened after the checkpoint (frame build, axle
  clamps, enclosure layout, battery size).
- **`FROM_CLAUDE.md`**: the design principles to keep.

## What's where

| Folder | What |
|---|---|
| `firmware/source/` | ESP32-S3 firmware source (PlatformIO, Arduino-ESP32 3.x), with its full git history from 2.5.1 to 2.12.0 |
| `firmware/releases/` | Built firmware. For each version: `*-web-update.bin` (upload in the web page) and `*-usb-flash-at-0x0.bin` (flash over USB at address 0x0) |
| `pi/` | Onboard-computer side: protocol code (`rover_proto.py`), reference client `rover_link.py`, a simulated ESP32 `rover_sim.py`, tests |
| `docs/PROTOCOL.md` | The UDP protocol between the ESP32 and the onboard computer (v4), complete |
| `docs/PI_HANDOFF.md` | Start point for building the onboard-computer software |
| `docs/firmware-spec.md`, `docs/firmware-2.6-feature-plan.md` | Firmware specification and feature plan (exported from the Claude docs) |
| `docs/check-drawings/` | Drawings for the bench checks (where to measure) |
| `sheets/` | Bench-check results (carrier outputs and inputs, PDB-1, BDB-1) and the BOM, as CSV |
| `boards/` | RCB-1 Rev 3, PDB-1 Rev 1, BDB-1 Rev 1: generator source, images, JLCPCB gerbers; `boards/manufacturing/` has BOM/CPL and the LCSC hand-solder list |
| `tools/` | Board generators (KiCad files `*_routed.kicad_pcb`), schematic and page builders, check-sheet generators |
| `bom/` | Phased BOM spreadsheet |
| `mech/` | Axle clamps: **`axle-clamp-v4` is the final design** (models, slicer project, G-code, hardware, print settings); older v2, v3 and the Fusion export history; clamp analysis scripts |
| `drawings/` | Self-contained HTML pages: boards, electrical schematic, chassis concepts, electronics box, web control page mock, clamp v3 3D viewer |
| `logs/` | Serial logs, web-UI live-data exports, a support dump, a core dump (used for debugging firmware 2.9.x–2.10.x) |
| `photos/` | Build photos, measurements and screenshots, named by date |

## Status (2026-12-19)

- **Firmware:** 2.12.0 running on the bench. Carrier and PDB-1 bench checks pass; BDB-1
  check not done yet.
- **Frame:** assembled. Axle clamps final, first one printing; bolts bought.
- **Next:** clamp test fit, then printed pillars for the box above the battery.
- See `docs/STATUS-2026-12-19.md` for the open items.

## Safety note

- The rover's Wi-Fi hotspot ships with a default password built into the firmware.
- **Change it** in the web page (Settings › Network) and set a web password, or anyone
  nearby who knows the default can connect.
- Logs in this repo have the default password redacted.
