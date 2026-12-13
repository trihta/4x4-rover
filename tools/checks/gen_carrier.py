from gen7 import *
S = Sheet('RCB-1_Rev3/kicad/RCB-1.kicad_pcb', 'r/RCB.svg', 110, 100, extra_bottom=48, extra_top=6,
          title='Carrier RCB-1 Rev 3: input check (sheet "1 Carrier inputs")',
          foot='firmware 2.10.3 · page 1 of 3')
P = S.p
# --- on-board marks
for j, n in [('J3', 'FL'), ('J4', 'RL'), ('J5', 'FR'), ('J6', 'RR')]:
    S.ring(f'{j}.2', ORG); S.pinlbl(f'{j}.2', 'S', ORG, -2.2, 0.6, 'end')
    S.ring(f'{j}.3', WHT); S.pinlbl(f'{j}.3', 'GND', WHT, -2.2, 0.6, 'end')
    x, y = P(f'{j}.3'); S.lbl(x - 8.5, y + 0.7, f'{j} {n}', YEL, 'end', 1.8)
S.ring('SW1.1', PNK, 1.6); x, y = P('SW1.1'); S.lbl(x, y - 2.4, 'SW1 button', PNK, 'middle', 1.7)
for k, t, c in [('D5', 'D5 green', GRN), ('D6', 'D6 red', RED)]:
    S.ring(k, c, 1.5); x, y = P(k); S.lbl(x - 2.4, y + 0.6, t, c, 'end', 1.6)
for k, t in [('J15', 'J15 OLED'), ('J16', 'J16 INA228')]:
    x, y = P(k + '.1'); S.lbl(x + 3.75, y - 3.2, t, YEL, 'middle', 1.6)
x, y = P('J17.1'); S.lbl(x + 9, y + 3.8, 'J17 IMU (GY-521)', YEL, 'middle', 1.6)

# connector pins at the bottom edge, with pin-1 numbers
def pins(ref, n, cols):
    for i in range(1, n + 1):
        S.ring(f'{ref}.{i}', cols[i - 1] if isinstance(cols, list) else cols, 1.05, 0.45)
pins('J7', 5, [PUR, WHT, CYA, CYA, WHT])
pins('J8', 3, [RED, WHT, BLU])
pins('J9', 2, [RED, WHT])
pins('J12', 4, [BLU, BLU, PNK, WHT])
pins('J14', 8, [GRN, WHT] * 4)
pins('J19', 6, [BLU] * 4 + [RED, WHT])
S.pinlbl('J7.1', '1', YEL, 0, -1.8); S.pinlbl('J8.1', '1', YEL, 0, -1.8); S.pinlbl('J9.1', '1', YEL, 0, -1.8)
S.pinlbl('J12.1', '1', YEL, 0, -1.8); S.pinlbl('J14.1', '1', YEL, 0, -1.8); S.pinlbl('J19.1', '1', YEL, 2.0, 0.6)

# --- callout boxes under the board
Y = 106
def drop(ref_a, ref_b, bx, col):
    xa, ya = P(ref_a); xb, yb = P(ref_b)
    cx = (xa + xb) / 2
    S.poly([(cx, max(ya, yb) + 1.6), (cx, Y - 2), (bx, Y - 2), (bx, Y)], col)
b = S.box(-3, Y, ['1  AN0', '2  AN1', '3  AN2', '4  AN3', '5  +3.3 V', '6  GND'], BLU, head='J19 analog')
S.poly([(P('J19.1')[0] - 1.6, P('J19.1')[1]), (-3.5, P('J19.1')[1]), (-3.5, Y)], BLU)
b = S.box(13, Y, ['1  + (square)', '2  −'], RED, head='J9 battery sense')
drop('J9.1', 'J9.2', 20, RED)
b = S.box(13, Y + 13, ['1  +5 V', '2  GND', '3  i-BUS signal'], BLU, head='J8 RC receiver')
S.poly([(P('J8.2')[0], P('J8.2')[1] + 1.6), (P('J8.2')[0], Y - 4), (11.5, Y - 4), (11.5, Y + 16), (13, Y + 16)], BLU)
b = S.box(33, Y, ['1  E-stop', '2  GND', '3  bumper front', '4  bumper rear', '5  GND'], PUR, head='J7')
drop('J7.1', 'J7.5', 40, PUR)
b = S.box(55, Y, ['1-2  NTC 1 (controller L)', '3-4  NTC 2 (controller R)', '5-6  NTC 3 (battery)', '7-8  NTC 4 (ambient)'], GRN, head='J14 temperature')
drop('J14.1', 'J14.8', 62, GRN)
b = S.box(87, Y, ['1  mode Standalone', '2  mode Pi', '3  OFF button', '4  GND'], PNK, head='J12 panel')
drop('J12.1', 'J12.4', 95, PNK)
b = S.box(-3, Y + 28, ['Pin 2 (S) of J3–J6: speed input.', 'Tap it with a wire from J8 pin 1 (+5 V).', 'GND = pin 3 or any GND pin.'], ORG, head='Speed inputs')
b = S.box(42, Y + 28, ['Black probe: any GND pin', '(J7 pin 2, J19 pin 6, J3 pin 3).', 'Page: Debug › Live data, unless', 'the sheet says otherwise.'], INK, head='Meter and page')
S.render('/home/claude/out/check-carrier-inputs')
