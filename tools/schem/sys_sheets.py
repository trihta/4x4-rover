# System sheets for the BDB-1 era: block interconnect overview and the 42 V power path with BDB-1.
from sym import S

def overview():
    s = S(1400, 900)
    s.T(40, 40, 'Every block and every cable. Ref:connector on both ends. Same flag text on two places = same cable.', 'sm')
    # ---------------- battery path
    s.box(30, 70, 100, 120, 'BT1', 'Battery', ['36 V 10S', '30–42 V', 'BMS ≥ 30 A'])
    s.pin(130, 100, '+', 'r'); s.pin(130, 170, '−', 'r')
    s.L((130, 100), (150, 100), c='hv'); s.add('<circle class="conn" cx="155" cy="100" r="5"/>'); s.T(155, 86, 'XT90', 'tiny', 'middle')
    s.L((160, 100), (176, 100), c='hv'); s.fuse(200, 100, 'F1', '50 A MIDI', c='hv')
    s.L((224, 100), (245, 100), c='hv'); s.sw(265, 100, 'S1', 'isolator', c='hv')
    s.L((285, 100), (305, 100), c='hv')
    s.add('<rect class="sym shunt" x="305" y="92" width="40" height="16"/>'); s.T(325, 84, 'RS1 shunt 50 A', 'ref sm', 'middle')
    s.L((345, 100), (400, 100), c='hv'); s.dot(375, 100, 'hv')
    s.sw(420, 100, 'K1', 'contactor', c='hv', lab='b')
    s.L((440, 100), (520, 100), c='hv'); s.T(478, 92, '10 AWG', 'tiny', 'middle')
    s.L((420, 90), (420, 62), c='v12'); s.flag(420, 62, 'coil ← PDB J10', 'l', c='v12')
    # J3 tap
    s.L((375, 100), (375, 140), (400, 140), c='hvs'); s.fuse(430, 140, 'F2', '', c='hvs', lab='none')
    s.T(430, 160, 'F2 10 A 58 V inline', 'sm', 'middle')
    s.L((454, 140), (520, 140), c='hvs')
    # INA228 on the shunt
    s.L((312, 108), (312, 200), c='sig'); s.L((338, 108), (338, 200), c='sig')
    s.box(255, 200, 130, 56, 'U10', 'INA228', ['VBUS ← shunt in'])
    s.flag(385, 238, 'RCB J16 (I²C)', 'r')
    # battery minus
    s.L((130, 170), (150, 170), (150, 300), (520, 300), c='gndp'); s.T(300, 294, 'battery −, 10 AWG', 'tiny', 'middle')
    # ---------------- BDB-1
    s.box(520, 60, 280, 270, 'BDB-1', 'battery board')
    s.note(530, 175, ['42 V side, 58 V fuses only', 'F1–F4 15 A, one per controller', 'F5 7.5 A converter feed', 'F6 2 A precharge + sense', 'MOSFET precharge 2 × 22 Ω', 'SMCJ43A clamp, BAT/BUS LEDs'])
    s.pin(520, 100, 'J1 BUS+ stud', 'l'); s.pin(520, 140, 'J3 BAT+ in', 'l'); s.pin(520, 300, 'J2 BAT− stud', 'l')
    outs = [('FL', 90), ('RL', 160), ('FR', 230), ('RR', 300)]
    for i, (n, y) in enumerate(outs):
        s.pin(800, y, f'J{11+i} {n}', 'r')
    s.pin(580, 330, 'J15 CONV', 'b'); s.pin(735, 330, 'J5 PRE', 'b'); s.pin(782, 330, 'J6', 'b')
    # ---------------- controllers + motors
    for i, (n, y) in enumerate(outs):
        by = 60 + i * 70
        s.L((800, y), (860, y), c='hv12'); s.T(830, y - 5, '+ / −', 'tiny', 'middle')
        s.box(860, by, 140, 62, f'U{6+i}', f'ZS-X11H {n}', [f'ctrl ← RCB J{3+i}'])
        s.pin(1000, by + 22, 'UVW', 'r'); s.pin(1000, by + 46, 'HALL', 'r')
        mx = 1075
        s.L((1000, by + 22), (mx - 18, by + 22), c='ph'); s.L((1000, by + 46), (mx - 18, by + 46), (mx - 18, by + 40), c='sig')
        s.add(f'<circle class="sym" cx="{mx}" cy="{by + 31}" r="18"/>'); s.T(mx, by + 35, 'M', 't', 'middle')
        s.T(mx + 24, by + 35, f'{n} hub motor 350 W', 'sm')
    s.T(1060, 345, 'phases 3 × 14 AWG, hall 5-wire (+5 V, GND, A, B, C)', 'tiny', 'middle')
    # ---------------- converter
    s.L((580, 330), (580, 365), c='hvs'); s.T(586, 352, '+/− 1.5 mm²', 'tiny')
    s.box(530, 365, 170, 56, 'U1', 'DC-DC 20–60 → 12 V', ['10 A, non-isolated'])
    s.L((580, 421), (580, 470), c='v12'); s.T(586, 452, 'XT60, 2.5 mm²', 'tiny')
    # precharge wire PDB J11 + -> BDB J5
    s.L((735, 330), (735, 470), c='v12'); s.T(741, 400, 'PRE +12 V', 'tiny'); s.T(741, 412, '(+ wire only)', 'tiny')
    # battery sense BDB J6 -> RCB J9
    s.L((782, 330), (782, 355), (930, 355), (930, 400), c='hvs'); s.T(855, 350, 'VBAT, VH 2-pin', 'tiny', 'middle')
    # ---------------- PDB-1
    PX, PY, PW, PH = 520, 470, 260, 320
    s.box(PX, PY, PW, PH, 'PDB-1', 'power board 12 V', off=30)
    s.note(PX + 60, 545, ['7.5 A input fuse,', 'reverse protection,', 'main switch (Pololu),', 'E-stop loop for coils,', '8 fused high-side', 'outputs, 5 V 2 A'])
    s.pin(580, PY, 'J1 12V', 't'); s.pin(735, PY, 'J11 PRE', 't')
    s.pin(PX, 545, 'J2', 'l'); s.pin(PX, 600, 'J3', 'l'); s.pin(PX, 625, 'J3', 'l'); s.pin(PX, 700, 'J10 CONT', 'l')
    s.pin(PX + PW, 505, 'J4', 'r'); s.pin(PX + PW, 545, 'J5 5V', 'r')
    loads = [('J12 PI', 'Pi 5 via 5 V 5 A buck'), ('J13 LIDAR', 'LD19 via 5 V buck'), ('J14 LIGHT', 'LED light bar'),
             ('J15 AUX1', 'spare 5 A'), ('J16 AUX2', 'spare 5 A'), ('J17 NET', 'Ethernet switch (always on)')]
    for i, (p, d) in enumerate(loads):
        y = 620 + i * 27
        s.pin(PX + PW, y, p, 'r'); s.L((PX + PW, y), (PX + PW + 20, y), c='v12'); s.flag(PX + PW + 20, y, d, 'r', c='v12')
    s.flag(PX, 700, 'K1 contactor coil', 'l', c='v12')
    # Pololu
    s.box(300, 480, 150, 80, 'U2', 'Pololu 2813', ['latching switch'])
    s.pin(450, 545, 'VIN GND VOUT', 'r'); s.L((450, 545), (PX, 545), c='v12')
    s.pin(300, 545, 'A OFF', 'l'); s.L((300, 545), (285, 545)); s.flag(285, 545, 'RCB J10', 'l')
    # E-stop
    s.box(300, 585, 150, 75, 'S2', 'E-stop 2NC', ['NC1: coil loop', 'NC2: to the ESP32'])
    s.L((450, 600), (PX, 600), c='v12'); s.L((450, 625), (PX, 625), c='v12'); s.T(485, 594, 'NC1', 'tiny', 'middle')
    s.pin(300, 645, 'NC2', 'l'); s.L((300, 645), (285, 645)); s.flag(285, 645, 'RCB J7', 'l')
    # panel
    s.box(30, 680, 220, 100, 'Panel', '22 mm', ['ON button → Pololu A', 'OFF button, mode selector', 'green + red lamps', 'all → RCB J12 (8-way)'])
    # ---------------- carrier
    CX, CY, CW, CH = 900, 400, 240, 205
    s.box(CX, CY, CW, CH, 'RCB-1', 'carrier', off=30)
    s.note(CX + 62, 470, ['ESP32-S3-ETH', 'firmware 2.5', '2 × MCP23017', '2 × ADS1115', '74HCT245 buffer'])
    s.pin(930, CY, 'J9', 't')
    s.pin(CX, 505, 'J13', 'l'); s.pin(CX, 545, 'J11', 'l')
    s.L((PX + PW, 505), (CX, 505), c='sig'); s.T(840, 517, 'ribbon 10-way 1:1', 'tiny', 'middle')
    s.L((PX + PW, 545), (CX, 545), c='v5'); s.T(840, 539, '+5 V, JST PH', 'tiny', 'middle')
    lefts = [('J10', 'Pololu', 465), ('J7', 'E-stop, bumpers', 485), ('J12', 'panel', 585)]
    for p, d, y in lefts:
        s.pin(CX, y, p, 'l'); s.L((CX, y), (CX - 12, y)); s.flag(CX - 12, y, d, 'l')
    rights = [('J3–J6', 'ZS-X11H FL RL FR RR ctrl'), ('J16', 'INA228'), ('J15', 'OLED SSD1306'), ('J17', 'IMU GY-521'),
              ('J14', 'NTC × 4'), ('J8', 'i-BUS RX (phase 2)'), ('ETH', 'Ethernet switch')]
    for i, (p, d) in enumerate(rights):
        y = 425 + i * 26
        s.pin(CX + CW, y, p, 'r'); s.L((CX + CW, y), (CX + CW + 12, y)); s.flag(CX + CW + 12, y, d, 'r')
    # legend
    lx, ly = 30, 360
    s.T(lx, ly, 'CABLES', 'tbh')
    items = [('hv', '10 AWG main path'), ('hv12', '14 AWG controller feeds'), ('hvs', 'battery voltage, fused, thin'),
             ('gndp', 'battery −'), ('v12', '+12 V'), ('v5', '+5 V'), ('sig', 'signal'), ('ph', 'motor phase')]
    for i, (c, t) in enumerate(items):
        y = ly + 18 + i * 17
        s.L((lx, y), (lx + 36, y), c=c); s.T(lx + 44, y + 4, t, 'sm')
    s.note(30, 820, ['Ground: battery − reaches everything through BDB-1 J2. The converter is non-isolated, so the 12 V and 5 V grounds are the same node.',
                     'E-stop NC1 removes coil power from K1 and precharge in hardware; NC2 tells the ESP32. Isolator off = everything off.',
                     'Only 58 V fuses on the battery side (F1, F2, BDB F1–F6).'])
    s.tblock(1, 3, 'System: block interconnect', rev='Rev 3', date='2026-11-09')
    return s.svg('Block interconnect')


def power():
    s = S(1400, 900)
    # ---------------- battery path
    s.box(40, 70, 100, 120, 'BT1', 'Battery', ['36 V 10S', '30–42 V', 'BMS ≥ 30 A'])
    s.pin(140, 110, '+', 'r'); s.pin(140, 170, '−', 'r')
    s.L((140, 110), (160, 110), c='hv'); s.add('<circle class="conn" cx="165" cy="110" r="5"/>'); s.T(165, 96, 'J1 XT90', 'ref sm', 'middle')
    s.L((170, 110), (186, 110), c='hv'); s.fuse(210, 110, 'F1', '50 A MIDI', c='hv')
    s.L((234, 110), (260, 110), c='hv'); s.sw(280, 110, 'S1', 'isolator', c='hv')
    s.L((300, 110), (320, 110), c='hv')
    s.add('<rect class="sym shunt" x="320" y="102" width="50" height="16"/>'); s.T(345, 93, 'RS1 50 A / 75 mV', 'ref sm', 'middle')
    s.L((327, 118), (327, 145), c='sig'); s.L((363, 118), (363, 145), c='sig')
    s.box(300, 145, 110, 50, 'U10', 'INA228', ['I²C → RCB J16'])
    s.L((370, 110), (460, 110), c='hv'); s.dot(430, 110, 'hv')
    s.sw(480, 110, 'K1', 'contactor', c='hv', lab='t')
    s.L((500, 110), (575, 110), c='hv')
    # tap to J3
    s.L((430, 110), (430, 330), (476, 330), c='hvs'); s.fuse(500, 330, 'F2', '10 A 58 V inline', c='hvs')
    s.L((524, 330), (575, 330), c='hvs')
    # battery minus
    s.L((140, 170), (160, 170), (160, 420), (575, 420), c='gndp'); s.T(300, 414, 'battery −  (10 AWG)', 'sm', 'middle')
    # ---------------- BDB-1 frame
    s.add('<rect x="560" y="60" width="825" height="590" rx="4" style="fill:none;stroke:var(--muted);stroke-width:1.2;stroke-dasharray:6 5"/>')
    s.T(1375, 80, 'BDB-1 battery board', 'ref', 'end'); s.T(1375, 95, '130 × 78 mm, all parts fitted by JLCPCB', 'sm', 'end')
    for (x, y, t) in [(575, 110, 'J1 M5 stud BUS+'), (575, 330, 'J3 BAT+ in'), (575, 420, 'J2 M5 stud BAT−')]:
        s.add(f'<circle class="conn" cx="{x}" cy="{y}" r="5"/>'); s.T(x + 8, y - 8, t, 'ref sm')
    s.L((580, 420), (600, 420), c='gndp'); s.gnd(600, 420, c='gndp')
    # BUS rail
    s.L((580, 110), (1230, 110), c='hv'); s.T(1140, 104, 'BUS', 'netl hvt')
    names = ['FL', 'RL', 'FR', 'RR']
    for i, x in enumerate((650, 760, 870, 980)):
        s.dot(x, 110, 'hv'); s.L((x, 110), (x, 136), c='hv12')
        s.fuse(x, 160, f'F{i+1}', '15 A', v=True, c='hv12', lab='r')
        s.L((x, 184), (x, 215), c='hv12')
        s.box(x - 45, 215, 90, 50, f'J{11+i}', '', [f'→ {names[i]}'])
        s.pin(x, 215, '+', 't'); s.pin(x, 265, '−', 'b'); s.gnd(x, 265)
    s.note(650, 300, ['F1–F4: Littelfuse MINI 58 V 15 A (0997015). J11–J14: 14 AWG pair to each ZS-X11H.'])
    # TVS and BUS LED
    s.dot(1090, 110, 'hv'); s.L((1090, 110), (1090, 140), c='hvs')
    s.diode(1090, 160, 'D4', 'SMCJ43A', rot=270, lab='r'); s.L((1090, 180), (1090, 190), c='gnd'); s.gnd(1090, 190)
    s.dot(1180, 110, 'hv'); s.L((1180, 110), (1180, 135), c='hvs')
    s.res(1180, 155, 'R8', '47k', v=True); s.L((1180, 175), (1180, 185))
    s.diode(1180, 205, 'D3', 'BUS', rot=90, led=True, lab='r'); s.L((1180, 225), (1180, 232), c='gnd'); s.gnd(1180, 232)
    # ---------------- BAT_IN side
    s.L((580, 330), (760, 330), c='hvs'); s.T(690, 324, 'BAT_IN', 'netl hvt')
    s.dot(650, 330, 'hvs'); s.L((650, 330), (650, 356), c='hvs')
    s.fuse(650, 380, 'F5', '7.5 A', v=True, c='hvs', lab='l'); s.L((650, 404), (650, 440), c='hvs')
    s.box(605, 440, 90, 50, 'J15', '', ['→ U1 conv'])
    s.pin(630, 440, '+', 't'); s.pin(630, 490, '−', 'b'); s.gnd(630, 490)
    s.L((760, 330), (760, 356), c='hvs'); s.fuse(760, 380, 'F6', '2 A', v=True, c='hvs', lab='l')
    s.L((760, 404), (760, 430), (1030, 430), c='hvs'); s.T(775, 424, 'BAT_F', 'netl hvt')
    # J6 sense
    s.dot(800, 430, 'hvs'); s.L((800, 430), (800, 470), c='hvs')
    s.box(740, 470, 90, 50, 'J6', 'VH', ['→ RCB J9'])
    # BAT LED
    s.dot(890, 430, 'hvs'); s.L((890, 430), (890, 445), c='hvs')
    s.res(890, 465, 'R7', '47k', v=True, lab='l'); s.L((890, 485), (890, 495))
    s.diode(890, 515, 'D2', 'BAT', rot=90, led=True, lab='l'); s.L((890, 535), (890, 542), c='gnd'); s.gnd(890, 542)
    # gate network
    s.dot(935, 430, 'hvs'); s.L((935, 430), (935, 440), c='hvs')
    s.diode(935, 460, 'D1', '15 V', rot=270, lab='l'); s.L((935, 480), (935, 490))
    s.dot(965, 430, 'hvs'); s.L((965, 430), (965, 440), c='hvs')
    s.res(965, 460, '', '', v=True, lab='none'); s.T(972, 452, 'R1', 'ref sm'); s.T(972, 464, '47k', 'sm')
    s.L((965, 480), (965, 490)); s.L((935, 490), (988, 490)); s.dot(965, 490)
    s.pfet(1018, 490, 'Q1', 'IRFR5410', c='hvs')
    s.dot(1030, 430, 'hvs'); s.L((1030, 430), (1030, 460), c='hvs')
    s.L((965, 490), (965, 505)); s.res(965, 525, 'R2', '22k', v=True, lab='l'); s.L((965, 545), (965, 560))
    s.npn(953, 590, 'Q2', 'MMBT5551'); s.L((965, 620), (965, 628), c='gnd'); s.gnd(965, 628)
    s.L((923, 590), (910, 590)); s.dot(910, 590)
    s.res(910, 612, '', '', v=True, lab='none'); s.T(898, 610, 'R4 47k', 'sm', 'end'); s.L((910, 632), (910, 636), c='gnd'); s.gnd(910, 636)
    s.L((910, 590), (870, 590)); s.res(850, 590, 'R3', '22k', lab='t'); s.L((830, 590), (800, 590))
    s.box(700, 570, 100, 44, 'J5', '', ['PRE in'])
    s.pin(800, 590, '', 'r'); s.flag(700, 592, 'PDB J11 +', 'l', c='v12')
    # precharge resistors back to BUS
    s.L((1030, 520), (1030, 560), (1060, 560), c='hvs')
    s.res(1080, 560, 'R5', '22 Ω 5 W', c='hvs'); s.L((1100, 560), (1140, 560), c='hvs'); s.T(1120, 554, 'PRE_M', 'tiny', 'middle')
    s.res(1160, 560, 'R6', '22 Ω 5 W', c='hvs'); s.L((1180, 560), (1230, 560), (1230, 110), c='hvs'); s.dot(1230, 110, 'hv')
    s.T(1045, 545, 'PRE_D', 'tiny')
    s.note(1110, 600, ['Q1 on while PRE = 12 V:', '44 Ω charges the controllers', 'in < 1 s, then K1 closes', '(firmware 1.5 s + 0.3 s).'])
    # ---------------- 12 V side summary
    s.T(40, 480, 'CONVERTER AND COILS', 'tbh')
    s.flag(120, 520, 'BDB J15 +', 'l', c='hvs'); s.L((120, 520), (150, 520), c='hvs')
    s.box(150, 495, 160, 85, 'U1', 'DC-DC 12 V 10 A')
    s.note(158, 572, ['in 20–60 V, non-isolated'])
    s.pin(150, 520, 'IN+', 'l'); s.pin(150, 545, 'IN−', 'l'); s.L((150, 545), (130, 545), c='gnd'); s.gnd(130, 545)
    s.pin(310, 520, 'OUT+', 'r'); s.pin(310, 545, 'OUT−', 'r')
    s.L((310, 520), (340, 520), c='v12'); s.flag(340, 520, 'PDB J1 XT60', 'r', c='v12'); s.L((310, 545), (328, 545), c='gnd'); s.gnd(328, 545)
    for cx, k, src, t in [(130, 'K1', 'PDB J10 +', 'contactor coil 12 V')]:
        s.flag(cx, 640, src, 'l', c='v12'); s.L((cx, 640), (cx + 40, 640), (cx + 40, 658), c='v12')
        s.coil(cx + 40, 680, k, t, v=True, lab='r'); s.L((cx + 40, 702), (cx + 40, 715), c='gnd'); s.flag(cx + 40, 724, 'PDB J10 −', 'r', c='gnd')
    s.note(40, 760, ['K1 coil and Q1 gate drive both come from PDB-1 through the E-stop NC1 loop (PDB J3),',
                     'so the E-stop opens the contactor and stops precharge without the ESP32.'])
    # legend
    lx, ly = 40, 230
    s.T(lx, ly, 'WIRES', 'tbh')
    items = [('hv', '10 AWG battery path / BUS copper'), ('hv12', '15 A branches, 14 AWG'), ('hvs', 'battery voltage, fused, low current'),
             ('gndp', 'battery − / GND'), ('v12', '+12 V'), ('sig', 'signal')]
    for i, (c, t) in enumerate(items):
        y = ly + 18 + i * 18
        s.L((lx, y), (lx + 36, y), c=c); s.T(lx + 44, y + 4, t, 'sm')
    s.note(40, 830, ['F2 sits at the contactor end of the J3 wire. Nothing rated below 58 V on this sheet. Board details: BDB-1 README.'])
    s.tblock(2, 3, 'System: 42 V power, BDB-1', rev='Rev 3', date='2026-11-09')
    return s.svg('42 V power and BDB-1')
