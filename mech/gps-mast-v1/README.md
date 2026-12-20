# GPS mast v1 (2026-12-20)

Matek **M8Q-5883** (u-blox SAM-M8Q + QMC5883L compass, 20 × 20 × 10 mm, 7 g) on a Ø10/8 carbon tube.
Antenna ~400 mm above the clip → compass well clear of motors, steel and power wiring.

## Parts
| File | What | Notes |
|---|---|---|
| `GpsMount.obj` | socket (30 mm on the tube) + 45° cone + Ø45 × 8 plate + cradle | cradle 20.4 inside, walls 1.6 × 9 mm, 12 mm wire notch over the cable channel; forward arrow engraved |
| `Dome.obj` | Ø49 cover, 2 mm wall | skirt Ø45.4 on the Ø45 plate, 1 mm ledge, 0.4 mm snap lip — **no screws** |
| `Stick.obj` | carbon tube Ø10/8 × 355 | bought part; GPS wires run inside it |
| `FrameClip.obj` | bottom clip, 2 × M4 (27 mm apart) into T-nuts | Ø6.5 hole in the floor for the wires |
| `assembly-earlier.obj` | whole mast, earlier revision | for reference only |

Still to make: **second clip** ~100 mm higher (same clip, hole straight through) — stops the mast whipping.

## Assembly
- Wires: the far end of the SH1.0-6P cable is bare → thread it down the tube, crimp/solder at the bottom.
- GPS module on 2 layers of thick double-sided foam tape in the cradle, connector side over the wire notch.
- Compass: arrow on the board forward = Ardupilot "Rotation None"; otherwise set the rotation in software.
- Glue the tube into the GpsMount; M3 pinch (or snug fit) at the clips so the mast can come off.
- Steel screws near the module: avoid (A2/nylon/brass only).

## Print
- GpsMount: socket-down, **5–8 mm brim** (small footprint, tall part), no supports.
- Dome: opening down, light-coloured PETG/PCTG, no carbon/metal-filled filament.
- FrameClip: lie on the flat back of the plate (layers along the tube); ream bore with a 10 mm drill.

## Known / accepted
The dome lip has no lead-in and sits ~0.6 mm below the plate (see `review/4-lip-final-note.png`).
Accepted as is. If it's hard to push on: chamfer the bottom inside edge of the skirt with a deburring tool.
If it rattles: a turn of tape round the plate rim.
