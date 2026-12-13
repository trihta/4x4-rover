from gen7 import *
S = Sheet('BDB-1_Rev1/kicad/BDB-1.kicad_pcb', 'r/BDB.svg', 130, 78, extra_bottom=30, extra_top=6,
          title='Battery board BDB-1: 12 V bench check (sheet "3 BDB-1")', foot='firmware 2.10.3 · page 3 of 3')
P = S.p
# studs
for k, c, t in [('J1', RED, 'J1 stud BUS+'), ('J2', WHT, 'J2 stud BAT− (GND)')]:
    S.ring(k, c, 4.2, 0.7); x, y = P(k); S.lbl(x + 5.5, y + (0.6 if k == 'J1' else -5.0), t, YEL, 'start', 1.8)
# D4
S.ring('D4.1', PNK, 1.6, 0.5); S.ring('D4.2', PNK, 1.6, 0.5)
x, y = P('D4.1'); S.lbl(x - 2.2, y + 0.6, 'D4', PNK, 'end', 1.8)
# right-hand terminals
for k, c in [('J3.1', RED), ('J3.2', RED), ('J5.1', BLU), ('J5.2', BLU)]:
    S.ring(k, c, 1.5, 0.5)
S.ring('J6.1', RED, 1.5, 0.5); S.ring('J6.2', MUT, 1.2, 0.4)
x, y = P('J3.2'); S.lbl(x - 6.0, y + 3.2, 'J3 12 V +', RED, 'end', 1.6)
x, y = P('J5.2'); S.lbl(x - 6.5, y + 3.2, 'J5 PRE', BLU, 'end', 1.6)
x, y = P('J6.1'); S.lbl(x - 2.6, y + 0.6, 'J6 + (square)', RED, 'end', 1.6)
# fuses
for i, n in enumerate(['M1 15A', 'M2 15A', 'M3 15A', 'M4 15A', 'CONV 7.5A', 'PRE 2A'], 1):
    x, y = P(f'F{i}.2'); S.lbl(x, y + 3.6, f'F{i} {n}', YEL, 'middle', 1.4)
# LEDs
for k, t in [('D2', 'D2 BAT'), ('D3', 'D3 BUS')]:
    S.ring(k, GRN, 1.5, 0.5); x, y = P(k); S.lbl(x + 2.2, y + 0.6, t, GRN, 'start', 1.6)
# outputs
for j, n in [(11, 'M1'), (12, 'M2'), (13, 'M3'), (14, 'M4'), (15, 'CONV')]:
    S.ring(f'J{j}.2', RED, 1.4, 0.5); S.ring(f'J{j}.1', WHT, 1.4, 0.5)
    x, y = P(f'J{j}.1'); S.lbl(x + 2.5, y - 3.4, f'J{j} {n}', YEL, 'middle', 1.5)
Y = 86
S.box(-3, Y, ['12 V adapter: + to J3 (either hole),', '− to the J2 stud. Mains in last.', 'No battery, no controllers,', 'no fuses at the start.'], INK, head='Supply')
S.box(42, Y, ['J11-J15: − left, + right (red ring).', 'J6: lower pin (square) = +.', 'Black probe on the J2 stud', 'or any terminal − (white ring).'], RED, head='Measuring')
S.box(88, Y, ['At 12 V the BAT and BUS LEDs', 'are dim (47 k): shade them.', 'D4 (pink): must be removed', 'before the 48 V pack.'], GRN, head='LEDs and D4')
S.render('/home/claude/out/check-bdb')
