from gen7 import *
S = Sheet('PDB-1_Rev1/kicad/PDB-1.kicad_pcb', 'r/PDB.svg', 130, 85, extra_bottom=30, extra_top=6,
          title='Power board PDB-1: bench check (sheet "2 PDB-1")', foot='firmware 2.10.3 · page 2 of 3')
P = S.p
# J1 XT60
S.ring('J1.2', RED, 2.2, 0.6); S.ring('J1.1', WHT, 2.2, 0.6)
x, y = P('J1.2'); S.lbl(x, y + 0.8, '+', RED, 'middle', 2.6)
x, y = P('J1.1'); S.lbl(x, y + 0.8, '−', WHT, 'middle', 2.6)
x, y = P('J1.2'); S.lbl((x + P('J1.1')[0]) / 2, y - 4.2, 'J1 12 V in', YEL, 'middle', 1.8)
# J2 switch terminal
for k, c, t in [('J2.1', RED, '1 VIN'), ('J2.2', WHT, '2 GND'), ('J2.3', ORG, '3 VOUT')]:
    S.ring(k, c, 1.5, 0.5)
S.poly([P('J2.1'), (P('J2.1')[0], -2.5), (P('J2.3')[0], -2.5), P('J2.3')], ORG, 0.35)
S.lbl((P('J2.1')[0] + P('J2.3')[0]) / 2, -3.0, 'J2: switch = link 1 to 3', ORG, 'middle', 1.5)
# J3 E-stop loop
S.ring('J3.1', PUR, 1.5, 0.5); S.ring('J3.2', PUR, 1.5, 0.5)
S.poly([P('J3.1'), (P('J3.1')[0], -2.5), (P('J3.2')[0], -2.5), P('J3.2')], PUR, 0.35)
S.lbl((P('J3.1')[0] + P('J3.2')[0]) / 2, -3.0, 'J3 E-stop link', PUR, 'middle', 1.5)
# J4
x, y = P('J4.1'); S.ring('J4.1', CYA, 1.1, 0.45); S.lbl(x - 2.0, y + 0.6, 'J4 pin 1', CYA, 'end', 1.5)
# V12_SW test point on F9 input
S.dot('F9.1', ORG, 1.5); x, y = P('F9.1'); S.lbl(x + 1.5, y - 5.0, 'point C (V12)', ORG, 'end', 1.6)
# fuse names
for i, n in enumerate(['MAIN 7.5A', 'CONT 5A', 'PI 5A', 'LIDAR 2A', 'LIGHT 5A', 'AUX1 5A', 'AUX2 5A', 'NET 2A', 'LOGIC 2A'], 1):
    x, y = P(f'F{i}.1'); yy = (y + P(f'F{i}.2')[1]) / 2
    S.lbl(x + 3.2 if i == 1 else x, (yy + 0.6) if i == 1 else y - 2.4, f'F{i} {n}', YEL, 'start' if i == 1 else 'middle', 1.35)
# 5 V out
S.ring('J5.1', RED, 1.2, 0.5); S.ring('J5.2', WHT, 1.2, 0.5)
x, y = P('J5.1'); S.lbl(x + 1.0, y - 3.0, 'J5 5 V out: 1 + / 2 −', YEL, 'middle', 1.5)
# U1 orientation
S.ring('U1.1', PNK, 1.5, 0.5); x, y = P('U1.1'); S.lbl(x - 2.2, y - 1.6, 'U1 IN (square)', PNK, 'end', 1.4)
# LEDs
for k, t in [('D2', 'BUS'), ('D3', '5V')]:
    S.ring(k, GRN, 1.4, 0.5); x, y = P(k); S.lbl(x + 2.0, y + 0.6, f'{k} {t}', GRN, 'start', 1.5)
for i, n in enumerate(['CONT', 'PRE', 'PI', 'LIDAR', 'LIGHT', 'AUX1', 'AUX2', 'NET']):
    S.ring(f'D{10+i}', GRN, 1.3, 0.45)
# outputs
for i, n in enumerate(['CONT', 'PRE', 'PI', 'LIDAR', 'LIGHT', 'AUX1', 'AUX2', 'NET']):
    j = 10 + i
    S.ring(f'J{j}.2', RED, 1.4, 0.5); S.ring(f'J{j}.1', WHT, 1.4, 0.5)
    x, y = P(f'J{j}.1'); S.lbl(x + 2.55, y + 4.6, f'J{j} {n}', YEL, 'middle', 1.4)
Y = 92
S.box(-3, Y, ['J10-J17: − left, + right (red ring).', 'LED above each output follows it.', 'Black probe on any output −', '(white ring) or on J1 −.'], RED, head='Outputs')
S.box(45, Y, ['12 V adapter, at least 1 A. No current', 'limit: do the no-beep checks first.', 'Check + and − of the plug first.', 'Mains in last; unplug = off.', 'Switch = wire link J2 pin 1 to 3.'], INK, head='Supply')
S.box(91, Y, ['Measure J5 = 5.0 V', 'BEFORE the carrier', 'goes on it (step P3).'], PNK, head='5 V for the carrier')
S.render('/home/claude/out/check-pdb')
