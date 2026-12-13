# Schematic of PDB-1 drawn from the design data (values and refs read from design.py).
import sys, importlib.util
spec = importlib.util.spec_from_file_location('pdbd', '../pdb/design.py')
D = importlib.util.module_from_spec(spec); spec.loader.exec_module(D)
from sym import S
P = D.P
def v(ref): return P[ref]['val']

def term(s, ref, x, y, names, title, side='r', w=96, cls=None):
    """Connector box; pins on the right (side r) or left (side l). Returns pin coordinates."""
    h = 36 + len(names) * 22
    s.box(x, y, w, h, ref, title)
    pts = []
    for i, n in enumerate(names):
        py = y + 44 + i * 22
        px = x + w if side == 'r' else x
        s.pin(px, py, f'{i+1} {n}' if side == 'l' else f'{n} {i+1}', side)
        pts.append((px, py))
    return pts

def sheet1():
    s = S(1400, 900)
    s.T(40, 50, 'INPUT, REVERSE PROTECTION, MAIN SWITCH', 'tbh')
    Y = 190
    s.box(40, 150, 110, 80, 'J1', 'XT60 male'); s.pin(150, 194, '+ 2', 'r'); s.pin(150, 216, '− 1', 'r')
    s.T(48, 222, 'polarised', 'tiny')
    j1 = [(150, 194), (150, 216)]
    s.L(j1[1], (175, j1[1][1]), (175, j1[1][1] + 6), c='gnd'); s.gnd(175, j1[1][1] + 6)
    s.L(j1[0], (196, Y), c='v12'); s.fuse(220, Y, 'F1', v('F1').split()[-1] + ' mini blade', c='v12')
    s.L((244, Y), (300, Y), c='v12')
    s.T(262, Y - 8, 'V12_FU', 'tiny', 'middle')
    # Q0 drawn sideways: drain (input) left, source right; gate below
    s.box(300, Y - 25, 90, 50, 'Q0', v('Q0')); s.pin(300, Y, 'D', 'l'); s.pin(390, Y, 'S', 'r'); s.pin(345, Y + 25, 'G', 'b')
    s.T(345, Y - 32, 'reverse polarity', 'tiny', 'middle')
    s.L((390, Y), (720, Y), c='v12'); s.T(455, Y - 8, 'V12_F', 'netl v12t', 'middle')
    # Q0 gate: R7 to GND, zener D5 gate to source
    s.L((345, Y + 25), (345, 270), c='sig'); s.dot(345, 270)
    s.res(345, 300, 'R7', v('R7'), v=True, lab='l'); s.L((345, 270), (345, 280)); s.L((345, 320), (345, 330), c='gnd'); s.gnd(345, 330)
    s.L((345, 270), (385, 270)); s.diode(405, 270, 'D5', v('D5') + ' (15 V)', rot=0, lab='b'); s.L((425, 270), (440, 270), (440, Y), c='v12'); s.dot(440, Y, 'v12')
    s.T(300, 368, 'Reversed input (bench supply): Q0 stays off,', 'tiny'); s.T(300, 380, 'body diode blocks. In the rover the XT60 prevents it.', 'tiny')
    # TVS and C1
    for x, ref in ((490, 'D1'), (590, 'C1')):
        s.dot(x, Y, 'v12'); s.L((x, Y), (x, 240), c='v12')
        if ref == 'D1': s.diode(x, 260, ref, v(ref), rot=270, lab='r')
        else: s.cap(x, 256, ref, v(ref), v=True)
        s.L((x, 280 if ref == 'D1' else 272), (x, 290), c='gnd'); s.gnd(x, 290)
    # J2 Pololu VIN branch
    s.dot(540, Y, 'v12'); s.L((540, Y), (540, 110), c='v12'); s.net(544, 110, 'to J2-1 Pololu VIN', c='v12')
    # Q1 main switch, sideways: source left, drain right
    s.box(720, Y - 25, 90, 50, 'Q1', v('Q1')); s.pin(720, Y, 'S', 'l'); s.pin(810, Y, 'D', 'r'); s.pin(765, Y + 25, 'G', 'b')
    s.T(765, Y - 32, 'main switch', 'tiny', 'middle')
    # gate network: R1 + C2 from V12_F to gate, R2 to Q2 collector
    s.dot(650, Y, 'v12'); s.L((650, Y), (650, 300), c='v12'); s.dot(650, 250, 'v12')
    s.L((650, 250), (690, 250), c='v12'); s.res(710, 250, 'R1', v('R1'), lab='t'); s.L((730, 250), (765, 250))
    s.L((650, 300), (694, 300), c='v12'); s.cap(710, 300, 'C2', v('C2'), v=False, lab='b'); s.L((726, 300), (765, 300))
    s.L((765, Y + 25), (765, 340)); s.dot(765, 250); s.dot(765, 300)
    s.res(765, 360, 'R2', v('R2'), v=True); s.L((765, 380), (765, 400))
    s.npn(753, 430, 'Q2', v('Q2')); s.L((765, 460), (765, 470), c='gnd'); s.gnd(765, 470)
    s.L((723, 430), (700, 430)); s.dot(700, 430); s.res(700, 470, 'R4', v('R4'), v=True, lab='l'); s.L((700, 490), (700, 500), c='gnd'); s.gnd(700, 500)
    s.L((700, 430), (680, 430)); s.res(660, 430, 'R3', v('R3'), lab='t'); s.L((640, 430), (610, 430)); s.net(606, 430, 'POL_EN (J2-3, Pololu VOUT)', 'end')
    s.note(40, 470, ['Pololu on  -> POL_EN about 12 V -> Q2 on -> Q1 gate pulled to 12 x 22k/32k = -8 V Vgs -> bus on.',
                      'C2 slows the gate: the bus rises in a few ms, so the 22 uF caps and the loads do not',
                      'cause an inrush spike. Pololu off or unplugged: R4 holds Q2 off, R1 holds Q1 off.'])
    # V12_SW bus and fuses
    BX = 900
    s.L((810, Y), (BX, Y), c='v12'); s.L((BX, 100), (BX, 600), c='v12'); s.dot(BX, Y, 'v12')
    s.T(BX + 6, 92, 'V12_SW bus', 'netl v12t')
    feeds = [('F2', 'EST_OUT', 'contactor and precharge coils, via the E-stop loop (sheet 2)'),
             ('F3', 'S_PI', 'Raspberry Pi channel'), ('F4', 'S_LIDAR', 'LiDAR channel'), ('F5', 'S_LIGHT', 'light bar channel'),
             ('F6', 'S_AUX1', 'spare channel 1'), ('F7', 'S_AUX2', 'spare channel 2'), ('F8', 'NET_OUT', 'always on: J17 (network switch)'),
             ('F9', 'LOGIC_IN', '5 V supply for the carrier, below')]
    for k, (ref, net, what) in enumerate(feeds):
        y = 130 + k * 42
        s.dot(BX, y, 'v12'); s.L((BX, y), (BX + 36, y), c='v12'); s.fuse(BX + 60, y, ref, '', c='v12', lab='t')
        s.T(BX + 60, y + 18, v(ref).split()[-1], 'tiny', 'middle')
        s.L((BX + 84, y), (BX + 110, y), c='v12'); s.net(BX + 114, y, net, c='v12'); s.T(BX + 114, y + 12, what, 'tiny')
    # bus caps and LED
    s.dot(BX, 480, 'v12'); s.L((BX, 480), (850, 480), c='v12')
    for x, ref in ((850, 'C3'), (810, 'C4')):
        s.L((x, 480), (x, 494), c='v12'); s.cap(x, 510, ref, '', v=True, lab='none'); s.L((x, 526), (x, 540), c='gnd'); s.gnd(x, 540)
    s.L((850, 480), (810, 480), c='v12'); s.dot(850, 480, 'v12')
    s.T(796, 504, 'C4', 'ref sm', 'end'); s.T(864, 504, 'C3', 'ref sm'); s.T(830, 574, 'C3, C4 22uF 25V', 'sm', 'middle')
    s.dot(BX, 580, 'v12'); s.L((BX, 580), (870, 580), (870, 600), c='v12'); s.res(870, 620, 'R5', v('R5'), v=True, lab='l')
    s.L((870, 640), (870, 650)); s.diode(870, 670, 'D2', 'BUS on', rot=90, led=True, lab='l'); s.L((870, 690), (870, 700), c='gnd'); s.gnd(870, 700)
    # 5 V section
    s.T(40, 560, 'POLOLU CONNECTION', 'tbh')
    j2 = term(s, 'J2', 40, 580, ['VIN', 'GND', 'VOUT'], 'Pololu #2813', w=120)
    s.L(j2[0], (200, j2[0][1]), c='v12'); s.net(204, j2[0][1], 'V12_F', c='v12')
    s.L(j2[1], (190, j2[1][1]), (190, j2[1][1] + 6), c='gnd'); s.gnd(190, j2[1][1] + 6)
    s.L(j2[2], (230, j2[2][1])); s.net(234, j2[2][1], 'POL_EN')
    s.note(40, 700, ['The Pololu switch is powered from V12_F (always live). Its A pin and OFF pin go to',
                     'the carrier (ON button SW1, ESP32 GPIO 42). Its output only switches Q1;',
                     'no load current flows through the Pololu.'])
    s.T(960, 640, '5 V FOR THE CARRIER', 'tbh')
    Y5 = 690
    s.net(950, Y5, 'LOGIC_IN', c='v12'); s.L((950, Y5), (1020, Y5), c='v12')
    s.dot(990, Y5, 'v12'); s.L((990, Y5), (990, Y5 + 14), c='v12'); s.cap(990, Y5 + 30, 'C5', v('C5'), v=True, lab='l'); s.L((990, Y5 + 46), (990, Y5 + 60), c='gnd'); s.gnd(990, Y5 + 60)
    s.box(1020, Y5 - 40, 130, 80, 'U1', 'K7805-2000R3'); s.pin(1020, Y5, '1 IN', 'l'); s.pin(1150, Y5, 'OUT 3', 'r'); s.pin(1085, Y5 + 40, 'GND 2', 'b')
    s.T(1085, Y5 + 22, '5 V 2 A SIP buck', 'tiny', 'middle')
    s.L((1085, Y5 + 40), (1085, Y5 + 54), c='gnd'); s.gnd(1085, Y5 + 54)
    s.L((1150, Y5), (1275, Y5), (1275, 754), (1295, 754), c='v5'); s.T(1200, Y5 - 8, '+5V', 'netl v5t')
    s.dot(1170, Y5, 'v5'); s.L((1170, Y5), (1170, Y5 + 14), c='v5'); s.cap(1170, Y5 + 30, 'C6', v('C6'), v=True, lab='r'); s.L((1170, Y5 + 46), (1170, Y5 + 60), c='gnd'); s.gnd(1170, Y5 + 60)
    s.dot(1240, Y5, 'v5'); s.L((1240, Y5), (1240, 712), c='v5'); s.res(1240, 732, 'R6', v('R6'), v=True); s.L((1240, 752), (1240, 760)); s.diode(1240, 780, 'D3', '5V', rot=90, led=True); s.L((1240, 800), (1240, 806), c='gnd'); s.gnd(1240, 806)
    j5 = term(s, 'J5', 1295, 710, ['+5V', 'GND'], 'PH to J11', side='l', w=92)
    s.L(j5[1], (1285, j5[1][1]), (1285, j5[1][1] + 20), c='gnd'); s.gnd(1285, j5[1][1] + 20)
    s.tblock(1, 2, 'PDB-1: input and bus', rev='PDB-1 Rev 1', date='2026-11-09')
    return s.svg('PDB-1 sheet 1')

def sheet2():
    s = S(1400, 900)
    s.T(40, 50, 'TYPICAL SWITCHED CHANNEL (x7: CONT, PRE, PI, LIDAR, LIGHT, AUX1, AUX2)', 'tbh')
    s.T(40, 66, 'CONT only: SMAJ10A D27 in series with D20 (zener-assisted release, less arcing); 1N4148W D28 across LED D10', 'tiny')
    X = 380
    s.net(100, 130, 'S_x (fused, from sheet 1)', c='v12'); s.L((100, 130), (X + 12, 130), (X + 12, 160), c='v12')
    s.dot(290, 130, 'v12'); s.L((290, 130), (290, 145), c='v12'); s.res(290, 165, 'R3x', '22k', v=True, lab='l'); s.L((290, 185), (290, 190))
    s.dot(290, 190); s.L((290, 190), (X - 30, 190)); s.pfet(X, 190, 'Q1x', 'AO4407A')
    s.L((290, 190), (290, 210)); s.res(290, 230, 'R4x', '10k', v=True, lab='l'); s.L((290, 250), (290, 270))
    s.npn(278, 300, 'Q2x', 'MMBT3904'); s.L((290, 330), (290, 340), c='gnd'); s.gnd(290, 340)
    s.L((248, 300), (230, 300)); s.dot(230, 300); s.res(230, 340, 'R2x', '10k', v=True, lab='l'); s.L((230, 360), (230, 370), c='gnd'); s.gnd(230, 370)
    s.L((230, 300), (210, 300)); s.res(190, 300, 'R1x', '2.2k', lab='t'); s.L((170, 300), (150, 300)); s.net(146, 300, 'EN_x (J4, 3.3 V)', 'end')
    s.L((X + 12, 220), (X + 12, 260), (640, 260), c='v12'); s.T(X + 30, 254, 'O_x', 'netl v12t')
    for x in (470, 530): s.dot(x, 260, 'v12')
    s.L((470, 260), (470, 280), c='v12'); s.diode(470, 300, 'D2x', 'SS34', rot=270, lab='l'); s.L((470, 320), (470, 340), c='gnd'); s.gnd(470, 340)
    s.L((530, 260), (530, 280), c='v12'); s.res(530, 300, 'R5x', '2.2k', v=True); s.L((530, 320), (530, 330)); s.diode(530, 350, 'D1x', 'on', rot=90, led=True); s.L((530, 370), (530, 380), c='gnd'); s.gnd(530, 380)
    jt = term(s, 'J1x', 640, 216, ['+ load', '− load'], 'output', side='l', w=110)
    s.L((640, jt[1][1]), (620, jt[1][1]), (620, jt[1][1] + 8), c='gnd'); s.gnd(620, jt[1][1] + 8)
    s.note(40, 420, ['EN_x high (3.3 V): Q2x on, gate pulled to S - 12 x 22k/32k = about -8 V (AO4407A max +-25 V) -> output on.',
                     'EN_x low, open, carrier unpowered or MCP23017 in reset: R2x keeps Q2x off, R3x keeps the gate at the',
                     'source -> output off. Inductive loads (contactor, relay) freewheel through D2x when switched off.',
                     'The LED shows the output voltage, so a blown fuse or a missing E-stop loop shows as LED off.'])
    # E-stop loop
    s.T(820, 50, 'E-STOP LOOP FOR THE CONTACTOR AND PRECHARGE COILS', 'tbh')
    s.net(820, 120, 'V12_SW', c='v12'); s.L((820, 120), (856, 120), c='v12'); s.fuse(880, 120, 'F2', '5A', c='v12', lab='t'); s.L((904, 120), (960, 120), c='v12')
    s.T(930, 112, 'EST_OUT', 'tiny', 'middle')
    j3 = term(s, 'J3', 960, 96, ['EST_OUT', 'COIL_IN'], 'E-stop', side='l', w=100)
    s.L((1060, j3[0][1]), (1120, j3[0][1]), c='v12'); s.sw(1140, j3[0][1], 'S2a', '', nc=True, c='v12', lab='t'); s.L((1160, j3[0][1]), (1190, j3[0][1]), (1190, j3[1][1]), (1060, j3[1][1]), c='v12')
    s.T(1140, j3[0][1] + 36, 'external, mushroom E-stop', 'tiny', 'middle')
    s.L((960, j3[1][1]), (930, j3[1][1]), (930, 220), c='v12'); s.T(936, 200, 'COIL_IN', 'netl v12t')
    s.L((860, 220), (1060, 220), c='v12'); s.dot(930, 220, 'v12')
    s.T(860, 244, 'source of Q10 (CONT)', 'tiny'); s.T(1000, 244, 'source of Q11 (PRE)', 'tiny')
    s.note(820, 280, ['Pressing the E-stop removes the supply of both coil channels in hardware,',
                      'whatever the firmware does. The second NC contact (S2b) goes to the carrier',
                      'E-stop input, so the firmware also stops and later restarts with precharge.',
                      'Use a 2NC E-stop: with only S2a wired, releasing it would close K1 at once.',
                      'No E-stop wired: put a wire link across J3, or the motors never get power.'])
    # J4 connector and channel table
    j4 = term(s, 'J4', 820, 380, ['EN_CONT', 'GND', 'EN_PRE', 'GND', 'EN_PI', 'EN_LIDAR', 'EN_LIGHT', 'EN_AUX1', 'EN_AUX2', 'GND'], 'from carrier J13', side='r', w=200)
    for gi in (1, 3, 9): s.L(j4[gi], (1050, j4[gi][1]), c='gnd')
    s.L((1050, j4[1][1]), (1050, j4[9][1] + 8), c='gnd'); s.gnd(1050, j4[9][1] + 8)
    s.note(1080, 424, ['Shrouded IDC 2x5 (keyed), 1:1 ribbon.', 'CONT and PRE sit opposite GND: a', 'mirrored cable keeps them off.', 'Carrier side: 1 k series per line;', 'pull-downs are the R2x here.'])
    rows = [('CH', 'source', 'fuse', 'FET', 'parts', 'output')]
    for k, (name, frate, fet) in enumerate(D.CH):
        f = {'CONT': 'F2 5A (shared)', 'PRE': 'via F2', 'NET': 'F8 2A'}.get(name)
        if not f:
            fr = [r for r, p in P.items() if r.startswith('F') and p['val'].startswith(name + ' ')][0]
            f = fr + ' ' + v(fr).split()[-1]
        src = 'COIL_IN' if name in ('CONT', 'PRE') else ('V12_SW' if name == 'NET' else f'S_{name}')
        parts = (f'Q{10+k} Q{20+k} R{10+k} R{20+k} R{30+k} R{40+k} D{20+k}' + (' D27' if name == 'CONT' else '') if fet else 'none (always on)')
        rows.append((name, src, f, 'AO4407A' if fet else '—', parts + f'  LED D{10+k} R{50+k}', f'J{10+k}'))
    ys = 640
    cols = [40, 110, 200, 330, 420, 760]
    s.T(40, ys - 20, 'CHANNELS', 'tbh')
    for i, r in enumerate(rows):
        for c, t in zip(cols, r): s.T(c, ys + i * 20, t, 'ref sm' if i == 0 else 'sm')
    s.tblock(2, 2, 'PDB-1: channels and E-stop', rev='PDB-1 Rev 1', date='2026-11-09')
    return s.svg('PDB-1 sheet 2')

if __name__ == '__main__':
    css = open('style.css').read()
    html = f'<style>{css}</style><body style="background:#eee">' + sheet1() + sheet2() + '</body>'
    open('pdb_test.html', 'w').write(html)
