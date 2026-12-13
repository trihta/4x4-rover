# Auto-drawn schematic of the carrier board from design.py (net-label style).
import sys
sys.path.insert(0, '../pcb')
from design import P, east, west_mod
from sym import S

PN = {
 'U2': {1:'DIR',2:'A1',3:'A2',4:'A3',5:'A4',6:'A5',7:'A6',8:'A7',9:'A8',10:'GND',11:'B8',12:'B7',13:'B6',14:'B5',15:'B4',16:'B3',17:'B2',18:'B1',19:'OE',20:'VCC'},
 'U3': {1:'GPB0',2:'GPB1',3:'GPB2',4:'GPB3',5:'GPB4',6:'GPB5',7:'GPB6',8:'GPB7',9:'VDD',10:'VSS',11:'NC',12:'SCL',13:'SDA',14:'NC',
        15:'A0',16:'A1',17:'A2',18:'RESET',19:'INTB',20:'INTA',21:'GPA0',22:'GPA1',23:'GPA2',24:'GPA3',25:'GPA4',26:'GPA5',27:'GPA6',28:'GPA7'},
 'U4': {1:'ADDR',2:'ALRT',3:'GND',4:'AIN0',5:'AIN1',6:'AIN2',7:'AIN3',8:'VDD',9:'SDA',10:'SCL'},
}
gp = {2:'VSYS',3:'GND',5:'3V3',6:'IO21',7:'IO17',8:'GND',9:'IO16',10:'IO18',12:'IO15',13:'GND',14:'IO3',15:'IO2',16:'IO1',18:'GND',19:'IO44',
      1:'VBUS',4:'3V3_EN',11:'RUN',17:'IO0',20:'IO43',40:'IO33',39:'IO34',38:'GND',37:'IO35',36:'IO36',35:'IO37',34:'IO38',33:'GND',32:'IO39',
      31:'IO40',30:'IO41',29:'IO42',28:'GND',27:'IO45',26:'IO46',25:'IO47',24:'IO48',23:'GND',22:'IO19',21:'IO20'}
def netc(n):
    if n in ('GND',): return 'gnd'
    if n in ('+5V','VSYS'): return 'v5'
    if n == '+3V3': return 'v33'
    if n == 'VBAT_IN': return 'hv'
    return 'sig'

def ic(s, ref, x, y, left, right, title, w=150, sub=''):
    n = max(len(left), len(right)); h = 40 + n*22
    s.box(x, y, w, h, ref, title, [sub] if sub else [])
    for k, (pn, name, net) in enumerate(left):
        py = y + 44 + k*22
        s.pin(x, py, f'{pn} {name}', 'l')
        if net: s.L((x, py), (x-40, py), c=netc(net)); s.net(x-42, py, net, 'end', c=netc(net)+'' if netc(net)!='sig' else 'sig')
        else: s.T(x-8, py+4, '×', 'sm', 'end')
    for k, (pn, name, net) in enumerate(right):
        py = y + 44 + k*22
        s.pin(x+w, py, f'{name} {pn}', 'r')
        if net: s.L((x+w, py), (x+w+40, py), c=netc(net)); s.net(x+w+42, py, net, 'start', c=netc(net))
        else: s.T(x+w+8, py+4, '×', 'sm')
    return h

def two(s, ref, x, y, n1, n2, val, kind='res'):
    s.L((x-40, y), (x-20, y), c=netc(n1)); s.net(x-42, y, n1, 'end', c=netc(n1))
    if kind == 'res': s.res(x, y, lab='none')
    elif kind == 'cap': s.cap(x, y, v=False, lab='none')
    else: s.diode(x, y, rot=0 if kind=='diode' else 0, lab='none', led=(kind=='led'))
    s.L((x+20, y), (x+40, y), c=netc(n2)); s.net(x+42, y, n2, 'start', c=netc(n2))
    s.T(x, y-10, f'{ref} {val}', 'tiny', 'middle')

def nets_of(ref): return P[ref]['nets']

def sheetA():
    s = S(1400, 900)
    left = [(41-k, gp[41-k], west_mod.get(41-k)) for k in range(1, 21)]
    right = [(k, gp[k], east.get(k)) for k in range(1, 21)]
    ic(s, 'J1/J2', 560, 60, left, right, 'ESP32-S3-ETH sockets', w=260, sub='RJ45 end at the top. Left = J2, right = J1')
    s.note(60, 70, ['Module pin numbers as printed in the','Waveshare pinout (VBUS = 1).','',
                    'Not connected (×): VBUS, 3V3_EN,','IO19/20 (USB), IO33–37 (PSRAM).','IO0 and IO43 go to header J22 (sheet E).','RUN (EN) resets the MCP23017 through R26.','',
                    'IO3, IO45, IO46 are strapping pins:','10 k pull-downs R5, R7, R8 keep 45/46','low at reset.'])
    y = 360
    s.T(60, y, 'POWER ENTRY', 'tbh')
    qn = nets_of('Q4')
    ic(s, 'Q4', 200, 690, [(3, 'D', qn['3'])], [(2, 'S', qn['2']), (1, 'G', qn['1'])], 'AO3401A', w=110)
    s.T(60, 800, 'Q4: reverse protection on J11. A reversed 5 V plug leaves it off.', 'sm')
    for k, (ref, kind) in enumerate([('D2','diode'),('C4','cap'),('C6','cap'),('D3','led'),('R25','res')]):
        n = nets_of(ref)
        n1, n2 = (n['2'], n['1']) if ref in ('D2','D3') else (n['1'], n['2'])
        two(s, ref, 200, y+40+k*40, n1, n2, P[ref]['val'], kind)
    s.T(60, y+260, 'D2 feeds VSYS through a Schottky so USB 5 V and the', 'sm')
    s.T(60, y+275, 'board 5 V never push into each other. D3 = power LED.', 'sm')
    s.tblock(1, 5, 'Carrier: ESP32 sockets', rev='Rev 3', date='2026-11-09')
    return s.svg('Carrier sheet A')

def sheetB():
    s = S(1400, 900)
    u = P['U2']['nets']
    left = [(k, PN['U2'][k], u.get(str(k))) for k in [1,2,3,4,5,6,7,8,9,10]]
    right = [(k, PN['U2'][k], u.get(str(k))) for k in [20,19,18,17,16,15,14,13,12,11]]
    ic(s, 'U2', 540, 60, left, right, '74HCT245', w=160, sub='C5979')
    s.T(60, 70, 'PULL-DOWNS (boot state)', 'tbh')
    for k in range(8):
        n = nets_of(f'R{k+1}'); two(s, f'R{k+1}', 200, 100+k*34, n['1'], n['2'], '10k')
    two(s, 'C1', 200, 100+8*34, nets_of('C1')['1'], nets_of('C1')['2'], '100nF', 'cap')
    s.T(1000, 70, 'SERIES 100 Ω (cable protection)', 'tbh')
    for k in range(8):
        n = nets_of(f'R{47+k}'); two(s, f'R{47+k}', 1150, 100+k*34, n['1'], n['2'], '100')
    s.T(60, 440, 'CONTROLLER CONNECTORS (JST-XH 5)', 'tbh')
    for k, w in enumerate(['FL','RL','FR','RR']):
        ref = f'J{3+k}'; n = nets_of(ref)
        x0 = 60 + k*330; y0 = 470
        right = [(i, ['P','S','G','Z/F','BRK'][i-1], n[str(i)]) for i in range(1, 6)]
        ic(s, ref, x0+120, y0, [], right, f'ZS-X11H {w}', w=60)
        a, b2 = nets_of(f'R{9+2*k}'), nets_of(f'R{10+2*k}')
        two(s, f'R{9+2*k}', x0+150, y0+180+0, a['1'], a['2'], '10k')
        two(s, f'R{10+2*k}', x0+150, y0+215, b2['1'], b2['2'], P[f'R{10+2*k}']['val'])
    s.note(60, 780, ['Speed pulse S is 5 V: 10 k / 15 k divide it to 3.0 V for the ESP32.',
                     'Pin 1 of each connector = P (PWM). Crimp cables to the ZS-X11H: P and S on the',
                     '4-pin pad row, Z/F and BRAKE on the screw terminals, G to its GND.'])
    s.tblock(2, 5, 'Carrier: motor interface', rev='Rev 3', date='2026-11-09')
    return s.svg('Carrier sheet B')

def sheetC():
    s = S(1400, 900)
    u = P['U3']['nets']
    left = [(k, PN['U3'][k], u.get(str(k))) for k in [9,10,12,13,15,16,17,18,19,20,11,14]]
    right = [(k, PN['U3'][k], u.get(str(k))) for k in [21,22,23,24,25,26,27,28,1,2,3,4,5,6,7,8]]
    ic(s, 'U3', 520, 50, left, right, 'MCP23017 #1', w=170, sub='C47023, addr 0x20')
    s.T(60, 60, 'SUPPORT', 'tbh')
    rows = [('C7','cap'),('R26','res'),('R27','res'),('R28','res'),('R55','res'),('R18','res'),('R19','res'),
            ('R31','res'),('R32','res'),('D1','diode'),('R24','res'),('D4','diode')]
    for k, (ref, kind) in enumerate(rows):
        n = nets_of(ref); n1, n2 = (n['2'], n['1']) if ref in ('D1','D4') else (n['1'], n['2'])
        two(s, ref, 200, 95+k*30, n1, n2, P[ref]['val'], kind)
    s.T(400, 640, 'OUTPUT PULL-DOWNS', 'tbh')
    for k in range(7):
        n = nets_of(f'R{40+k}'); two(s, f'R{40+k}', 560, 670+k*28, n['1'], n['2'], '1k series')
    s.T(60, 520, 'BUZZER', 'tbh')
    q = nets_of('Q1'); bz = nets_of('BZ1')
    ic(s, 'Q1', 140, 540, [(1,'B',q['1'])], [(3,'C',q['3']),(2,'E',q['2'])], 'S8050', w=90)
    ic(s, 'BZ1', 140, 660, [(1,'+',bz['1'])], [(2,'−',bz['2'])], 'active 5 V', w=90)
    cons = [('J12','Panel',['SA','PI','OFF','GND','LAMP G−','LAMP R−','+5V','GND']),('J13','PDB J4, IDC 10',['CONT','GND','PRECH','GND','PI','LIDAR','LIGHT','AUX1','AUX2','GND']),
            ('J10','Pololu',['A','OFF','GND']),('J7','E-stop, bumpers',['ESTOP','GND','BUMP F','BUMP R','GND'])]
    x = 960
    y = 50
    for ref, t, names in cons:
        n = nets_of(ref)
        hh = ic(s, ref, x+120, y, [(i+1, names[i], n[str(i+1)]) for i in range(len(names))], [], t, w=150)
        y += hh + 20
    s.tblock(3, 5, 'Carrier: panel and aux IO', rev='Rev 3', date='2026-11-09')
    return s.svg('Carrier sheet C')

def sheetD():
    s = S(1400, 900)
    u = P['U4']['nets']
    ic(s, 'U4', 520, 50, [(k, PN['U4'][k], u.get(str(k))) for k in [8,3,1,2,9,10]], [(k, PN['U4'][k], u.get(str(k))) for k in [4,5,6,7]], 'ADS1115', w=150, sub='C37593, addr 0x48')
    s.T(60, 60, 'NTC DIVIDERS AND I²C', 'tbh')
    rows = [f'R{33+i}' for i in range(4)] + [f'C{9+i}' for i in range(4)] + ['C8', 'R37', 'R38']
    for k, ref in enumerate(rows):
        n = nets_of(ref); two(s, ref, 200, 95+k*34, n['1'], n['2'], P[ref]['val'], 'cap' if ref.startswith('C') else 'res')
    s.T(60, 500, 'BATTERY SENSE, i-BUS, E-STOP', 'tbh')
    for k, ref in enumerate(['R21','R22','C3','R20','R17','C2','R39']):
        n = nets_of(ref); two(s, ref, 200, 530+k*34, n['1'], n['2'], P[ref]['val'], 'cap' if ref.startswith('C') else 'res')
    cons = [('J14','NTC 1–4',['NTC1','GND','NTC2','GND','NTC3','GND','NTC4','GND']),('J15','OLED',['GND','3V3','SCL','SDA']),
            ('J16','INA228',['GND','3V3','SCL','SDA']),('J17','GY-521 IMU',['VCC','GND','SCL','SDA','XDA','XCL','AD0','INT']),
            ('J11','5 V in, JST PH',['+5V','GND']),('J9','VBAT, JST VH',['VBAT','GND']),('J8','i-BUS',['5V','GND','IBUS'])]
    x, y = 860, 50
    col = 0
    for ref, t, names in cons:
        n = nets_of(ref)
        hh = 40 + len(names)*22
        if y + hh > 800: y = 50; col += 1
        ic(s, ref, x + col*260 + 120, y, [(i+1, names[i], n.get(str(i+1))) for i in range(len(names))], [], t, w=110)
        y += hh + 16
    s.note(60, 760, ['J9 pin 1 carries the battery voltage (up to 42 V) to R21 only.',
                     'R21 200 k / R22 10 k: ratio 21, 2.0 V at 42 V. J9 is the only JST VH on the board: no other plug fits.'])
    s.tblock(4, 5, 'Carrier: sensors and power', rev='Rev 3', date='2026-11-09')
    return s.svg('Carrier sheet D')

def sheetE():
    s = S(1400, 900)
    u = P['U5']['nets']
    left = [(k, PN['U3'][k], u.get(str(k))) for k in [9,10,12,13,15,16,17,18,19,20,11,14]]
    right = [(k, PN['U3'][k], u.get(str(k))) for k in [21,22,23,24,25,26,27,28,1,2,3,4,5,6,7,8]]
    ic(s, 'U5', 300, 50, left, right, 'MCP23017 #2', w=170, sub='addr 0x21 (A0 = 3V3)')
    n = nets_of('J18')
    names = ['3V3','GND'] + [f'A{i}' for i in range(8)] + [f'B{i}' for i in range(8)] + ['+5V','GND']
    hh = ic(s, 'J18', 760, 50, [(i, names[i-1], n.get(str(i))) for i in range(1, 21)], [], 'Expansion, shrouded 2×10', w=200)
    two(s, 'C17', 120, 520, nets_of('C17')['1'], nets_of('C17')['2'], P['C17']['val'], 'cap')
    s.note(300, 470, ['GPA7 and GPB7 (J18 pins 10, 18) are outputs only', 'on current MCP23017 chips.'])
    u6 = P['U6']['nets']
    ic(s, 'U6', 300, 560, [(k, PN['U4'][k], u6.get(str(k))) for k in [8,3,1,2,9,10]], [(k, PN['U4'][k], u6.get(str(k))) for k in [4,5,6,7]], 'ADS1115 #2', w=150, sub='addr 0x49 (ADDR = 3V3)')
    for k, ref in enumerate(['R60','R61','R62','R63','C13','C14','C15','C16','C18']):
        nn = nets_of(ref); two(s, ref, 120, 590 + k*30, nn['1'], nn['2'], P[ref]['val'], 'cap' if ref.startswith('C') else 'res')
    j = nets_of('J19')
    ic(s, 'J19', 640, 600, [(i, ['AN0','AN1','AN2','AN3','3V3','GND'][i-1], j.get(str(i))) for i in range(1, 7)], [], 'Analog in', w=130)
    s.T(1000, 60, 'PANEL LAMPS AND ON-BOARD LEDS', 'tbh')
    for k, (q, rb, rp, led, rl, net) in enumerate([('Q2','R29','R56','D5','R58','LAMP_G'), ('Q3','R30','R57','D6','R59','LAMP_R')]):
        y0 = 80 + k*180
        qn = nets_of(q)
        ic(s, q, 1170, y0, [(1, 'B', qn['1'])], [(3, 'C', qn['3']), (2, 'E', qn['2'])], 'S8050', w=70)
        for i, ref in enumerate([rb, rp, rl, 'R64' if q == 'Q2' else 'R65']):
            nn = nets_of(ref); two(s, ref, 1060, y0 + 90 + i*28 - 0, nn['1'], nn['2'], P[ref]['val'])
        ln = nets_of(led); two(s, led, 1260, y0 + 118, ln['2'], ln['1'], P[led]['val'], 'led')
    s.note(1000, 470, ['Lamps: 5–6 V LED indicators, + to J12-7 (5 V),', '− to J12-5/6. R64/R65 limit the current to 30 mA.',
                       'D5/D6 light from 5 V whenever Q2/Q3 are on.'])
    s.T(1000, 530, 'BUTTONS AND SPARE HEADERS', 'tbh')
    for k, ref in enumerate(['SW1','SW2']):
        nn = nets_of(ref); two(s, ref, 1100, 550 + k*34, nn['1'], nn['2'], P[ref]['val'].split()[0] + ' button', 'res')
    y = 630
    for ref, t, names2 in [('J20','I²C spare',['GND','3V3','SCL','SDA']), ('J21','I²C spare',['GND','3V3','SCL','SDA']), ('J22','IO0 IO43',['IO0','IO43','GND'])]:
        nn = nets_of(ref)
        hh = ic(s, ref, 1000 + (0 if ref != 'J21' else 0) + 120 + (['J20','J21','J22'].index(ref))*0, y, [(i+1, names2[i], nn.get(str(i+1))) for i in range(len(names2))], [], t, w=90) if False else 0
    xs = {'J20': 860, 'J21': 1000, 'J22': 1140}
    for ref, t, names2 in [('J20','I²C spare',['GND','3V3','SCL','SDA']), ('J21','I²C spare',['GND','3V3','SCL','SDA']), ('J22','IO0 IO43',['IO0','IO43','GND'])]:
        nn = nets_of(ref)
        ic(s, ref, xs[ref] + 60, 640, [(i+1, names2[i], nn.get(str(i+1))) for i in range(len(names2))], [], t, w=118)
    s.note(860, 780, ['SW1 shorts the Pololu A pin (same as a panel ON button).', 'SW2 / J12 OFF: hold 1 s = orderly shutdown (firmware 2.5).',
                      'IO0 is the boot strap: do not hold it low at power-up.'])
    s.tblock(5, 5, 'Carrier: expansion', rev='Rev 3', date='2026-11-09')
    return s.svg('Carrier sheet E')
