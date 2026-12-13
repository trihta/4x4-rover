# Rover axle clamp v3 (one wheel; make 4)

Files: clamp3-upper-half.step/.stl, clamp3-lower-half.step/.stl, clamp3-bar.step (make 2 per wheel),
clamp3-assembly.step (frame corner, axle, motor, all parts and fasteners), clamp3.py (CadQuery source, all sizes at the top).

Coordinates: x along the side rail, y along the axle (0 = outer face of the rail), z up, 0 = underside of the frame.
Axle centre 14.65 below the frame (from your wheel model) - check on the real rover.

Key sizes: bore 16.3; D flat 5.65 from the centre in the upper half, from y=16.3 to 57.0 (axle flat 14.8..58.5 assumed);
mating faces 0.3 from the centre on both halves -> closed 13.2 across the flat, 15.7 across the round.
Bolts at x = +-15.5, rows y = 10 (under the rail slot) and y = 52. Holes 5.5.

Per wheel: 4x M5x40 socket head; 2x rotate-in T-nut M5 (rail bottom slot) + 2 more for the ears; 2x M5x12 (ears);
2x M5 nylock (inboard row); 2x flat bar 45x12x4 aluminium or steel, holes 5.5.
Tighten to about 1 Nm. Print: PETG/ASA, 6 walls, 6 top/bottom, 40-60% gyroid, mating face on the bed.
