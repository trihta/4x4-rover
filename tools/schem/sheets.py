from sym import S

def sheet1():
    s = S(1400, 900)
    # ---------------- battery path (+)
    s.box(40, 80, 110, 170, 'BT1', 'Battery', ['36 V Li-ion', '10S, 30–42 V', 'BMS ≥30 A'])
    s.pin(150, 120, '+', 'r'); s.pin(150, 230, '−', 'r')
    s.L((150,120),(180,120), c='hv'); s.add('<circle class="conn" cx="185" cy="120" r="5"/>')
    s.L((150,230),(180,230), c='gndp'); s.add('<circle class="conn" cx="185" cy="230" r="5"/>')
    s.T(185, 100, 'J1 XT90', 'ref sm', 'middle')
    s.L((190,120),(236,120), c='hv')
    s.fuse(260, 120, 'F1', '40 A MIDI 58 V', c='hv')
    s.L((284,120),(330,120), c='hv')
    s.sw(350, 120, 'S1', 'isolator', c='hv')
    s.L((370,120),(445,120), c='hv'); s.dot(410,120,'hv')
    s.L((410,120),(410,62), c='hvs'); s.flag(410, 62, 'VBAT_DIV → sheet 2', 'r', c='hv')
    s.add('<rect class="sym shunt" x="445" y="112" width="50" height="16"/>')
    s.T(432, 101, 'RS1 shunt 50 A/75 mV', 'ref sm')
    s.L((452,128),(452,165), c='sig'); s.flag(452, 165, 'INA_IN+', 'l')
    s.L((488,128),(488,165), c='sig'); s.flag(488, 165, 'INA_IN−', 'r')
    s.L((495,120),(660,120), c='hv'); s.dot(560,120,'hv'); s.dot(600,120,'hv')
    s.sw(680, 120, 'K1', 'contactor', c='hv', lab='t')
    s.L((700,120),(840,120),(840,140),(880,140), c='hv'); s.dot(790,120,'hv')
    # precharge
    s.L((600,120),(600,175),(630,175), c='hvs')
    s.sw(650, 175, 'K2', 'precharge relay', c='hvs', lab='b')
    s.L((670,175),(720,175), c='hvs')
    s.res(740, 175, 'R1', '47 Ω 10 W', c='hvs', lab='t')
    s.L((760,175),(790,175),(790,120), c='hvs')
    # distribution block
    s.box(880, 60, 110, 190, 'X1', 'LGY410028', ['100 A, 4 poles', '2 poles spare'])
    s.pin(880, 140, '+', 'l'); s.pin(880, 215, '−', 'l')
    s.pin(990, 140, '+', 'r'); s.pin(990, 215, '−', 'r')
    s.L((990,140),(1010,140), c='hv12'); s.L((1010,110),(1010,170), c='hv12'); s.dot(1010,140,'hv12')
    for i, n in enumerate(['FL', 'RL', 'FR', 'RR']):
        y = 110 + i*20
        s.L((1010,y),(1032,y), c='hv12'); s.T(1038, y+4, f'{n} V+', 'netl hvt')
    s.L((990,215),(1010,215), c='gnd12'); s.L((1010,195),(1010,255), c='gnd12'); s.dot(1010,215,'gnd12')
    for i, n in enumerate(['FL', 'RL', 'FR', 'RR']):
        y = 195 + i*20
        s.L((1010,y),(1032,y), c='gnd12'); s.T(1038, y+4, f'{n} V−', 'netl gndt')
    s.note(1100, 150, ['12 AWG to each ZS-X11H', '(sheet 2)'])
    s.note(1100, 230, ['X1 − is the single', 'ground star point'])
    # battery minus
    s.L((190,230),(860,230),(860,215),(880,215), c='gndp')
    # 12 V branch
    s.L((560,120),(560,246), c='hvs')
    s.fuse(560, 270, 'F2', '5 A, ≥60 V DC', v=True, c='hvs', lab='l')
    s.L((560,294),(560,355),(650,355), c='hvs')
    s.box(650, 265, 150, 110, 'U1', 'DC-DC', ['12 V 10 A out', 'in 20–60 V'])
    s.pin(650, 320, 'IN−', 'l'); s.pin(650, 355, 'IN+', 'l')
    s.pin(800, 320, 'OUT−', 'r'); s.pin(800, 355, 'OUT+', 'r')
    s.L((650,320),(600,320),(600,230), c='gnd'); s.dot(600,230,'gndp')
    # PDB-1 power board
    PX, PY, PW, PH = 870, 280, 300, 300
    s.box(PX, PY, PW, PH, 'PDB-1', 'power board', [])
    s.note(PX + 20, PY + 150, ['10 A fuse, reverse protection,', 'TVS, soft-start main switch,', 'fused high-side outputs,', 'LED on every output'])
    s.pin(PX, 320, 'J1 GND', 'l'); s.pin(PX, 355, 'J1 +12 V', 'l')
    s.L((800,320),(PX,320), c='gnd'); s.L((800,355),(PX,355), c='v12')
    outs = [('J10 CONT', 'K1 coil'), ('J11 PRE', 'K2 coil'), ('J12 PI', '12V_PI'), ('J13 LIDAR', '12V_LIDAR'),
            ('J14 LIGHT', '12V_LIGHT'), ('J15 AUX1', 'spare'), ('J16 AUX2', 'spare'), ('J17 NET', '12V_NET'), ('J5 5 V', '+5V carrier')]
    for i, (pin, dest) in enumerate(outs):
        y = PY + 30 + i * 28
        s.pin(PX + PW, y, pin, 'r'); s.L((PX + PW, y), (PX + PW + 30, y), c='v5' if 'J5' in pin else 'v12')
        s.flag(PX + PW + 30, y, dest, 'r', c='v5' if 'J5' in pin else 'v12')
    s.pin(PX + 40, PY + PH, 'J2', 'b'); s.pin(PX + 100, PY + PH, 'J3', 'b'); s.pin(PX + 180, PY + PH, 'J3', 'b'); s.pin(PX + 250, PY + PH, 'J4', 'b')
    # Pololu on J2
    s.L((PX + 40, PY + PH), (PX + 40, 610), (810, 610), c='v12')
    s.box(650, 560, 160, 80, 'U2', 'Pololu 2813', ['VIN GND VOUT → J2;', 'VOUT only drives the', 'PDB main switch'])
    s.pin(650, 600, 'A', 'l'); s.pin(730, 640, 'OFF', 'b')
    s.L((650, 600), (630, 600), c='sig'); s.flag(630, 600, 'A ← SW1 ON / carrier J10', 'l')
    s.L((730, 640), (730, 680), c='sig'); s.flag(730, 680, 'PWR_OFF ← GPIO 42', 'r')
    # E-stop loop on J3
    s.L((PX + 100, PY + PH), (PX + 100, 650), (PX + 120, 650), c='v12')
    s.sw(PX + 140, 650, 'S2a', 'E-stop NC 1', nc=True, c='v12', lab='b')
    s.L((PX + 160, 650), (PX + 180, 650), (PX + 180, PY + PH), c='v12')
    s.T(PX + 140, 700, 'cuts K1 and K2 coil power', 'tiny', 'middle')
    # J4 control
    s.L((PX + 250, PY + PH), (PX + 250, 640), c='sig'); s.flag(PX + 250, 640, 'J4 ← carrier J13', 'r')
    # coils
    s.T(300, 640, 'K1, K2 COILS', 'tbh')
    for cx, k, src in [(330, 'K1', 'PDB J10 +'), (520, 'K2', 'PDB J11 +')]:
        s.flag(cx, 670, src, 'l', c='v12'); s.L((cx, 670), (cx + 30, 670), (cx + 30, 688), c='v12')
        s.coil(cx + 30, 710, k, 'coil 12 V', v=True, lab='r'); s.L((cx + 30, 732), (cx + 30, 745), c='gnd'); s.gnd(cx + 30, 745)
    # legend
    lx, ly = 40, 330
    s.T(lx, ly, 'WIRES', 'tbh')
    items = [('hv', '10 AWG battery path'), ('hv12', '12 AWG controller feeds'),
             ('hvs', 'battery voltage, low current'), ('gndp', 'battery − / GND'),
             ('v12', '+12 V, 18 AWG (PDB outputs)'), ('v5', '+5 V / +3.3 V'), ('sig', 'signal, 22–24 AWG')]
    for i, (c, t) in enumerate(items):
        y = ly + 20 + i*20
        s.L((lx, y), (lx+40, y), c=c); s.T(lx+50, y+4, t, 'sm')
    s.note(40, 800, ['F2: on the 42 V side, use a fuse rated ≥60 V DC.  Coil flyback diodes are on the PDB.',
                     'Pololu off = PDB bus off = K1 open.  E-stop S2a cuts both coils without the ESP32; S2b tells the ESP32.',
                     'Details of PDB-1 and the carrier: see the boards page.'])
    s.tblock(1, 2, 'System: power', rev='Rev 3', date='2026-11-09')
    return s.svg('Sheet 1 power distribution')

def sheet2():
    s = S(1400, 900)
    s.box(330, 90, 190, 600, 'U4', 'ESP32-S3-ETH', ['W5500 uses GPIO 9–14'])
    left = [(150,'VSYS 5V'),(185,'GND'),(225,'3V3 out'),(290,'GPIO1 VBAT'),(400,'GPIO2 i-BUS'),
            (500,'GPIO21 E-stop'),(570,'GPIO42 pwr off')]
    for y, t in left: s.pin(330, y, t, 'l')
    right = [(150,'GPIO38 PWM FL'),(175,'GPIO39 PWM RL'),(200,'GPIO40 PWM FR'),(225,'GPIO41 PWM RR'),
             (260,'GPIO3 DIR L'),(285,'GPIO44 DIR R'),(310,'GPIO45 BRK L'),(335,'GPIO46 BRK R'),
             (385,'GPIO15 SPD FL'),(410,'GPIO16 SPD RL'),(435,'GPIO17 SPD FR'),(460,'GPIO18 SPD RR'),
             (540,'GPIO47 SDA'),(565,'GPIO48 SCL'),(620,'RJ45 ETH')]
    for y, t in right: s.pin(520, y, t, 'r')
    # supplies
    s.L((250,150),(330,150), c='v5'); s.flag(250, 150, '+5V', 'l', c='v5')
    s.L((300,185),(330,185), c='gnd'); s.gnd(300, 185)
    s.L((250,225),(330,225), c='v33'); s.flag(250, 225, '+3V3', 'l', c='v33')
    # battery divider
    s.flag(110, 290, 'VBAT_DIV', 'l', c='hv'); s.L((110,290),(130,290), c='hvs')
    s.res(150, 290, 'R2', '200 k', c='hvs')
    s.L((170,290),(330,290), c='sig'); s.dot(230,290); s.dot(270,290)
    s.L((230,290),(230,300)); s.res(230, 320, 'R3', '10 k', v=True, lab='l'); s.L((230,340),(230,350)); s.gnd(230, 350)
    s.L((270,290),(270,304)); s.cap(270, 320, 'C1', '100 n', lab='r'); s.L((270,336),(270,350)); s.gnd(270, 350)
    # i-BUS
    s.flag(150, 400, 'IBUS', 'l'); s.L((150,400),(210,400))
    s.res(230, 400, 'R4', '1 k'); s.L((250,400),(330,400))
    s.T(104, 425, 'phase 2', 'sm')
    # E-stop sense
    s.L((180,500),(150,500)); s.gnd(150, 500)
    s.sw(200, 500, 'S2a', 'E-stop NC 1', nc=True, lab='t')
    s.L((220,500),(330,500)); s.dot(280,500)
    s.res(280, 478, 'R5', '10 k', v=True); s.rail(280, 458, '+3V3')
    # power off
    s.L((330,570),(230,570)); s.dot(260,570); s.flag(230, 570, 'PWR_OFF', 'l')
    s.L((260,570),(260,580)); s.res(260, 600, 'R6', '10 k', v=True); s.L((260,620),(260,630)); s.gnd(260, 630)
    # 74HCT245
    s.box(640, 120, 140, 260, 'U5', '74HCT245', [])
    ab = [150,175,200,225,260,285,310,335]
    nets = ['P_FL','P_RL','P_FR','P_RR','DIR_L','DIR_R','BRK_L','BRK_R']
    for i, y in enumerate(ab):
        s.pin(640, y, f'A{i+1}', 'l'); s.pin(780, y, f'B{i+1}', 'r')
        s.L((520,y),(640,y)); s.dot(585,y)
        s.T(592, y-4, '↓10k', 'tiny')
        s.L((780,y),(840,y)); s.net(790, y, nets[i])
    s.T(710, 362, 'DIR→VCC · OE→GND', 'sm', 'middle')
    s.pin(680, 380, 'VCC', 'b'); s.pin(740, 380, 'GND', 'b')
    s.L((680,380),(680,400),(660,400), c='v5'); s.flag(660, 400, '+5V', 'l', c='v5')
    s.L((740,380),(740,392), c='gnd'); s.gnd(740, 392)
    # speed and I2C/ETH stubs
    for i, y in enumerate([385,410,435,460]):
        s.L((520,y),(600,y)); s.net(528, y, ['SPD_FL','SPD_RL','SPD_FR','SPD_RR'][i])
    s.L((520,540),(560,540)); s.flag(560, 540, 'SDA → sheet 3', 'r')
    s.L((520,565),(560,565)); s.flag(560, 565, 'SCL → sheet 3', 'r')
    s.L((520,620),(560,620)); s.flag(560, 620, 'ETH → switch / laptop', 'r')
    # controllers
    names = ['FL','RL','FR','RR']; side = ['L','L','R','R']
    for k in range(4):
        y0 = 90 + k*150; ref = f'U{6+k}'
        s.box(1010, y0, 190, 135, ref, f'ZS-X11H {names[k]}', [])
        for dy, t in [(35,'P  PWM'),(60,'S  speed'),(85,'G'),(105,'Z/F  dir'),(125,'BRAKE')]:
            s.pin(1010, y0+dy, t, 'l')
        for dy, t in [(35,'V+'),(60,'V−'),(85,'U V W'),(110,'HALL')]:
            s.pin(1200, y0+dy, t, 'r')
        s.L((1010,y0+35),(960,y0+35)); s.net(965, y0+35, f'P_{names[k]}')
        s.L((1010,y0+60),(980,y0+60))
        s.res(960, y0+60, f'R{10+2*k}', '10 k', lab='t')
        s.L((940,y0+60),(860,y0+60)); s.dot(910, y0+60)
        s.res(910, y0+80, f'R{11+2*k}', '20 k', v=True, lab='l'); s.gnd(910, y0+100)
        s.net(862, y0+60, f'SPD_{names[k]}')
        s.L((1010,y0+85),(975,y0+85), c='gnd'); s.net(978, y0+85, 'GND', c='gnd')
        s.L((1010,y0+105),(960,y0+105)); s.net(965, y0+105, f'DIR_{side[k]}')
        s.L((1010,y0+125),(960,y0+125)); s.net(965, y0+125, f'BRK_{side[k]}')
        s.L((1200,y0+35),(1235,y0+35), c='hv12'); s.T(1241, y0+39, '← X1 +', 'sm')
        s.L((1200,y0+60),(1235,y0+60), c='gnd12'); s.T(1241, y0+64, '← X1 −', 'sm')
        s.L((1200,y0+85),(1235,y0+85), c='ph'); s.T(1241, y0+89, f'→ motor {names[k]}', 'sm')
        s.L((1200,y0+110),(1235,y0+110)); s.T(1241, y0+114, '← Hall', 'sm')
    s.note(560, 680, ['ZS-X11H: blue pot fully counter-clockwise, PWM jumper/bridge set',
                      'for external PWM, pad 5 unconnected. Both controllers on a side',
                      'share DIR and BRAKE. S is 5 V: R10–R17 divide it to 3.3 V.',
                      'RN1 (10 k ×8): pull-downs on all eight inputs. GPIO 3, 45, 46 are',
                      'strapping pins: 45 and 46 must stay low at reset, so no pull-ups.',
                      'G pads are signal ground only. Bolt every V− lead firmly:',
                      'a loose V− would push motor current through the thin G wire.'])
    s.tblock(2, 4, 'Controller + drivers')
    return s.svg('Sheet 2 controller and motor drivers')

def sheet3():
    s = S(1400, 900)
    rails = [(90,'+3V3','v33'),(115,'SDA','sig'),(140,'SCL','sig'),(165,'GND','gnd')]
    for y, t, c in rails:
        s.L((120,y),(1180,y), c=c); s.T(112, y+4, t, f'netl {c}t', 'end')
    s.T(120, 64, 'from U4: 3V3, GPIO47 (SDA), GPIO48 (SCL), GND', 'sm')
    def drops(bx):
        for i, (y, t, c) in enumerate(rails):
            x = bx + 20 + i*25
            s.dot(x, y, c); s.L((x,y),(x,220), c=c); s.pin(x, 220, ['VCC','GND','SDA','SCL'][i] if False else '', 't')
            s.T(x, 233, ['VCC','GND','SDA','SCL'][i], 'tiny', 'middle')
    # INA228
    s.box(100, 220, 170, 130, 'U10', 'INA228', ['0x40 (A0, A1 to GND)', 'remove onboard shunt'], off=22)
    drops(100)
    s.pin(130, 350, 'IN+', 'b'); s.pin(190, 350, 'IN−', 'b'); s.pin(240, 350, 'VBUS', 'b')
    s.L((130,350),(130,385)); s.flag(130, 385, 'INA_IN+', 'l')
    s.L((190,350),(190,410)); s.L((240,350),(240,395),(190,395)); s.dot(190,395); s.flag(190, 410, 'INA_IN−', 'r')
    # ADS1115 + NTCs
    s.box(330, 220, 330, 120, 'U11', 'ADS1115', ['0x48 (ADDR to GND)'], off=22)
    drops(330)
    lab = [('NTC1','ctrl L'),('NTC2','ctrl R'),('NTC3','battery'),('NTC4','ambient')]
    for i, x in enumerate([370, 450, 530, 610]):
        s.pin(x, 340, f'A{i}', 'b')
        s.L((x,340),(x,440)); s.dot(x,430)
        s.L((x,430),(x+25,430),(x+25,420)); s.res(x+25, 400, lab='none', v=True); s.rail(x+25, 380, '3V3')
        s.L((x,430),(x-25,430),(x-25,439)); s.cap(x-25, 455, lab='none'); s.L((x-25,471),(x-25,480)); s.gnd(x-25, 480)
        s.ntc(x, 460, lab='none'); s.gnd(x, 480)
        s.T(x, 518, lab[i][0], 'ref sm', 'middle'); s.T(x, 532, lab[i][1], 'sm', 'middle')
    s.T(330, 560, 'Each input: 10 k to 3V3 (R20–R23), NTC 10 k B3950 to GND, 100 nF (C20–C23)', 'sm')
    # MPU, OLED
    s.box(700, 220, 140, 110, 'U12', 'MPU-6050', ['0x68', 'X fwd, Y left, Z up'], off=22); drops(700)
    s.box(870, 220, 140, 110, 'U13', 'OLED', ['SSD1306 0.96 in', '0x3C'], off=22); drops(870)
    # MCP23017
    s.box(1060, 230, 190, 390, 'U14', 'MCP23017', ['0x20–0x27, auto'], off=22)
    for i, (y, t, c) in enumerate(rails):
        x = 1080 + i*25
        s.dot(x, y, c); s.L((x,y),(x,230), c=c); s.T(x, 243, ['VCC','GND','SDA','SCL'][i], 'tiny', 'middle')
    for y, t in [(380,'GPA0'),(410,'GPA1'),(440,'GPA2'),(480,'GPA3'),(510,'GPA4'),(560,'GPA7 out')]:
        s.pin(1060, y, t, 'l')
    outs = [(330,'GPB0','CONTACTOR'),(360,'GPB1','PI_EN'),(390,'GPB2','LIDAR_EN'),(420,'GPB3','LIGHT_EN'),
            (450,'GPB4','AUX1_EN'),(480,'GPB5','AUX2_EN'),(530,'GPB6',None),(570,'GPB7',None)]
    for y, p, n in outs:
        s.pin(1250, y, p, 'r')
        if n: s.L((1250,y),(1280,y)); s.net(1284, y+5, n)
    for y, col, ref in [(530,'green','D4'),(570,'red','D5')]:
        s.L((1250,y),(1262,y)); s.res(1282, y, lab='none'); s.L((1302,y),(1310,y))
        s.diode(1330, y, lab='none', led=True); s.L((1350,y),(1360,y)); s.gnd(1360, y)
        s.T(1282, y-9, '1 k', 'tiny', 'middle'); s.T(1330, y+20, f'{ref} {col}', 'tiny', 'middle')
    s.L((1060,380),(1000,380)); s.flag(1000, 380, 'BTN_SENSE', 'l')
    s.box(870, 400, 110, 60, 'SW3', '', ['mode switch', 'mid = RC'])
    s.pin(980, 410, 'SA', 'r'); s.pin(980, 440, 'Pi', 'r'); s.pin(870, 425, '', 'l')
    s.L((980,410),(1060,410)); s.L((980,440),(1060,440)); s.L((870,425),(850,425), c='gnd'); s.gnd(850, 425)
    for y, t in [(480,'SW4 front bumper'),(510,'SW5 rear bumper')]:
        s.L((1060,y),(1030,y)); s.sw(1010, y, lab='none'); s.L((990,y),(960,y)); s.gnd(960, y)
        s.T(948, y+4, t, 'sm', 'end')
    s.L((1060,560),(1000,560)); s.flag(1000, 560, 'PRECHARGE', 'l')
    s.pin(1060, 600, 'GPA6 out', 'l')
    s.L((1060,600),(1030,600)); s.res(1010, 600, 'R7', '1 k', lab='t'); s.L((990,600),(850,600))
    s.box(780, 580, 70, 50, 'Q3', '', ['S8050'])
    s.pin(850, 600, 'B', 'r'); s.pin(815, 580, '', 't'); s.pin(815, 630, '', 'b')
    s.L((815,580),(815,562)); s.add('<circle class="sym" cx="815" cy="550" r="12"/>'); s.T(815, 554, 'BZ', 'pn', 'middle')
    s.L((815,538),(815,528), c='v5'); s.rail(815, 528, '+5V', c='v5'); s.gnd(815, 630)
    s.T(795, 554, 'BZ1 active 5 V', 'sm', 'end')
    s.note(60, 620, ['I²C runs at 3.3 V, 400 kHz. Most modules carry their own pull-ups; with five modules',
                     'the combined pull-up is about 2 k, which is fine.',
                     'INA_IN+ goes to the battery side of RS1, INA_IN− to the load side (sheet 1):',
                     'current must read positive while driving.',
                     'MCP23017 port A: inputs with pull-ups, GPA7 is the precharge output. Port B: outputs.',
                     'CONTACTOR → Q1, PRECHARGE → Q2 (sheet 1). PI_EN, LIDAR_EN, LIGHT_EN → sheet 4.',
                     'BTN_SENSE comes from D3 at the Pololu A pin (sheet 1).',
                     'NTC1 and NTC2 are taped to one left and one right controller heat sink.'])
    s.tblock(3, 4, 'Sensors and front panel')
    return s.svg('Sheet 3 sensors and front panel')

def sheet4():
    s = S(1400, 900)
    s.T(40, 46, 'Phase 2 and 3 additions. Nothing on this sheet is needed for Phase 1.', 'sm')
    # RC
    s.box(100, 80, 180, 110, 'U17', 'FS-iA6B', ['FlySky receiver', 'i-BUS port'])
    s.pin(280, 120, '5V', 'r'); s.pin(280, 145, 'GND', 'r'); s.pin(280, 170, 'i-BUS', 'r')
    s.L((280,120),(330,120), c='v5'); s.flag(330, 120, '+5V', 'r', c='v5')
    s.L((280,145),(310,145), c='gnd'); s.gnd(310, 145)
    s.L((280,170),(330,170)); s.flag(330, 170, 'IBUS → R4 → GPIO 2', 'r')
    s.note(560, 110, ['CH1 steer, CH2 throttle, CH5 arm, CH6 RC override, CH7 light bar.',
                      'Set the receiver to i-BUS output.'])
    # Pi
    s.flag(330, 280, 'PDB J12 PI (5 A)', 'l', c='v12'); s.L((330,280),(360,280), c='v12')
    s.box(360, 250, 140, 70, 'U15', 'buck', ['5 V 5 A, USB-C'])
    s.pin(360, 280, '', 'l'); s.pin(500, 280, '', 'r'); s.pin(430, 320, '', 'b'); s.gnd(430, 320)
    s.L((500,280),(560,280), c='v5')
    s.box(560, 230, 200, 150, 'U16', 'Raspberry Pi 5', ['4 GB'])
    s.pin(560, 280, 'USB-C', 'l'); s.pin(760, 280, 'ETH', 'r'); s.pin(600, 380, 'CSI', 'b'); s.pin(720, 380, 'USB', 'b')
    s.L((600,380),(600,430)); s.box(530, 430, 150, 40, 'U19', 'Camera 3 Wide', [])
    s.pin(600, 430, '', 't')
    # switch
    s.L((760,280),(1000,280))
    s.box(1000, 230, 180, 170, 'U18', 'Ethernet switch', ['5 port, 12 V'])
    s.pin(1000, 280, 'P1', 'l'); s.pin(1000, 310, 'P2', 'l'); s.pin(1000, 340, 'P3', 'l')
    s.pin(1060, 400, '12V', 'b'); s.pin(1120, 400, 'GND', 'b')
    s.L((1000,310),(960,310)); s.flag(960, 310, 'ETH (U4)', 'l')
    s.L((1000,340),(960,340)); s.T(955, 344, 'laptop / spare', 'sm', 'end')
    s.L((1060,400),(1060,430), c='v12'); s.flag(1060, 430, 'PDB J17 NET (always on)', 'l', c='v12')
    s.L((1120,400),(1120,410), c='gnd'); s.gnd(1120, 410)
    # LiDAR
    s.flag(330, 520, 'PDB J13 LIDAR (2 A)', 'l', c='v12'); s.L((330,520),(360,520), c='v12')
    s.box(360, 490, 140, 70, 'U20', 'buck', ['5 V 1 A'])
    s.pin(360, 520, '', 'l'); s.pin(500, 520, '', 'r'); s.pin(430, 560, '', 'b'); s.gnd(430, 560)
    s.L((500,520),(530,520),(530,540),(560,540), c='v5')
    s.box(560, 490, 170, 90, 'U21', 'LD19 LiDAR', ['12 m, 230400 baud'])
    s.pin(560, 540, '5V', 'l'); s.pin(560, 565, 'GND', 'l'); s.pin(730, 540, 'TX', 'r')
    s.L((560,565),(540,565), c='gnd'); s.gnd(540, 565)
    s.L((730,540),(800,540))
    s.box(800, 490, 150, 70, 'U22', 'USB-UART', ['LiDAR kit adapter'])
    s.pin(800, 540, 'RX', 'l'); s.pin(900, 490, '', 't')
    s.L((720,380),(720,450),(900,450),(900,490))
    # light bar
    s.flag(170, 700, 'PDB J14 LIGHT +', 'l', c='v12'); s.L((170,700),(200,700), c='v12')
    s.box(200, 670, 150, 60, 'LB1', 'LED light bar', [])
    s.T(275, 748, '9–32 V, ~36 W', 'sm', 'middle')
    s.pin(200, 700, '+', 'l'); s.pin(350, 700, '−', 'r')
    s.L((350,700),(400,700), c='gnd'); s.flag(400, 700, 'PDB J14 −', 'r', c='gnd')
    s.note(760, 640, ['All loads hang on PDB-1 outputs: each one fused, high-side switched',
                      '(the + wire), with the − back to the same terminal. The Pi and LiDAR',
                      'share ground through USB, so only high-side switching turns them off.',
                      'Ethernet: ESP32, Pi and a laptop on one switch, 192.168.50.x.'])
    s.tblock(3, 3, 'System: phase 2 and 3', rev='Rev 3', date='2026-11-09')
    return s.svg('Sheet 4 phase 2 and 3 additions')
