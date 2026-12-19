# Axle clamp v4 (owner's Fusion design, checked 2026-12-19)

The final design. It's the first one sent to print, on 2026-12-19.

- `TopClamp.obj`, `BottomClamp.obj`: Fusion exports, in mm. They share one coordinate system:
  - x: along the rail; clamp centre at x = 400;
  - y: along the axle; rail outer face at y = 355, nose to y = 360;
  - z: bore centre at z = 10; top half below it, bottom half above it.
- `print/AxleClamp_both-halves.3mf`: the PrusaSlicer project with both halves on one plate.
- `print/AxleClamp_both-halves_*.gcode`: the sliced file for Ender 3, PETG.
- Earlier versions are in `../fusion-exports/`; the section-analysis scripts are in `../analysis/`.

## Axle (measured)

- Ø16.0 round.
- One flat, 13.5 across (flat 5.5 from centre), 43.75 long.
- The flat faces up into the top (frame-side) half.

## Key dimensions

**Bore and clamping**

| Feature | Value |
|---|---|
| Bore | Ø16.3, 2 mm chamfer at the cable end |
| D flat (top half) | 5.55 from centre, y 301.5–344.5 (43.0 long) |
| Mating faces | top 9.6, bottom 10.4: 0.4 off centre each, so 0.8 squeeze when closed |
| Walls around bore | 6.85 top and bottom |
| Nose | 5 mm (y 355–360), 32.6 wide, R10 corners. Moves the wheel out 5 mm (the motor sat 3 mm from the frame) |
| Clamp bolts | 3 pairs at x ±14.5 from the axle, y 301.4 / 315.9 / 330.4 |

**Holes, pockets and seats**

| Feature | Value |
|---|---|
| Bottom half | Ø4.5 through |
| Top half | M4 heat-set insert pocket Ø5.7 × 8.9 deep from the frame face, then a Ø4.5 shoulder |
| Frame bolts | 2 into the rail's bottom slot at (376.95 / 423.05, 345). Ø4.5, counterbore Ø13 × 5.5 from the mating face |
| Neck bolt | 1 into the cross member's bottom slot at (400, 285). Ø4.5, on a raised pad in the bore: seat about Ø10 at 9.0 mm above the frame face |
| Alignment pins | 2 × Ø4.3, 4 mm tall, on the top half at (376.88, 330.34) and (423.05, 329.93) |
| Pin holes | Ø4.68 × 8 deep in the bottom half |

## Hardware (all A2 stainless, bought at Kamm 2026-12-18)

| Where | Part | Per clamp | Total (4 clamps) |
|---|---|---|---|
| Clamp bolts | DIN 912 M4×30 + DIN 9021 M4 washer (Ø12) | 6 | 24 |
| Clamp bolts | M4 heat-set insert, about 8 mm long, in the top half from the frame side | 6 | 24 |
| Frame bolts (rail) | DIN 912 M4×16 + DIN 125 M4 washer, into M4 slide-in T-nuts already in the frame | 2 | 8 |
| Neck bolt (cross member) | DIN 912 M4×16 + DIN 125 M4 washer, into an M4 T-nut | 1 | 4 |

- **Torque:** about 0.6–0.8 Nm. Tighten the clamp bolts in a cross pattern.
- **Re-check** after the first hours of driving.

## Print settings (PrusaSlicer, Ender 3, PETG)

| Setting | Value |
|---|---|
| Orientation | both halves **mating face up**. Top half: frame face on the bed, pins up. Bottom half: outside (bolt-head) face on the bed. The bores are then open channels with no overhangs, and no supports are needed |
| Layer height | 0.2 |
| Walls | 8 |
| Infill | 30 % gyroid |
| Top / bottom | 6 / 6, monotonic |
| Temperature | nozzle 235 °C, bed 70 °C |
| Fan | 20–50 % |
| Speeds (mm/s) | external 30, perimeters 40, infill 45, solid 30, top 25, first layer 20 |
| Accel | 500 |
| Result | about 10 h 16 min and 98 g per clamp (both halves) |

## Assembly

1. Press the inserts into the top half from the frame side, flush with the face.
2. Bolt the top half to the frame: 2 × M4×16 into the rail, 1 × M4×16 into the cross member.
3. Put the axle in, with the flat facing up into the D.
4. Fit the bottom half, pins into their holes.
5. Fit 6 × M4×30 with large washers, and tighten in a cross pattern.

## First-print checks

- **Inserts:** one insert goes in straight and ends flush.
- **Pins:** they drop into the holes. If tight, open the holes to Ø4.8.
- **On the axle:** no play, and an even seam gap of about 0.8 mm.
