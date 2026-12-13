# Rover power distribution board PDB-1 Rev 1 (12 V side). mm, origin top-left.
# 12 V bus in -> 10 A fuse -> reverse-polarity P-FET -> main P-FET switched by the Pololu
# -> V12_SW bus -> 8 fused channels (7 high-side P-FET switched, 1 always-on) + fused 5 V module.
W, H = 130.0, 85.0
L = '/usr/share/kicad/footprints/'
R0805 = ('Resistor_SMD', 'R_0805_2012Metric')
C0805 = ('Capacitor_SMD', 'C_0805_2012Metric')
LED0805 = ('LED_SMD', 'LED_0805_2012Metric')
SOT23 = ('Package_TO_SOT_SMD', 'SOT-23')
SO8 = ('Package_SO', 'SOIC-8_3.9x4.9mm_P1.27mm')
SMA = ('Diode_SMD', 'D_SMA')
SOD123 = ('Diode_SMD', 'D_SOD-123')
DPAK = ('Package_TO_SOT_SMD', 'TO-252-2')
FUSE = ('Fuse', 'Fuseholder_Blade_Mini_Keystone_3568')
TB2 = ('TerminalBlock_Phoenix', 'TerminalBlock_Phoenix_MKDS-1,5-2-5.08_1x02_P5.08mm_Horizontal')
TB3 = ('TerminalBlock_Phoenix', 'TerminalBlock_Phoenix_MKDS-1,5-3-5.08_1x03_P5.08mm_Horizontal')
TBH = ('TerminalBlock_Phoenix', 'TerminalBlock_Phoenix_MKDS-3-2-5.08_1x02_P5.08mm_Horizontal')
XH = lambda n: ('Connector_JST', f'JST_XH_B{n}B-XH-A_1x{n:02d}_P2.50mm_Vertical')

P = {}
def part(ref, fp, val, lcsc, x, y, rot, nets):
    P[ref] = dict(lib=fp[0], fp=fp[1], val=val, lcsc=lcsc, x=x, y=y, rot=rot, nets={str(k): v for k, v in nets.items()})

ZONES = []   # (net, [layers], (x0, y0, x1, y1)) solid copper areas; the router treats them as part of the net
def zone(net, x0, y0, x1, y1, layers=(0,)): ZONES.append((net, list(layers), (x0, y0, x1, y1)))

# ---------------------------------------------------------------- input, reverse protection, main switch
part('J1', ('Connector_AMASS', 'AMASS_XT60PW-M_1x02_P7.20mm_Horizontal'), 'XT60PW-M 12V IN', None, 19.1, 68.65, 180, {1:'GND', 2:'V12_IN'})   # polarised; AMASS marks pad 1 '-', pad 2 '+'
part('F1', FUSE, 'MAIN 7.5A', None, 21.4, 51.5, 270, {2:'V12_IN', 1:'V12_FU'})
# Q0: reverse-polarity protection (drain = tab = input side, source = protected bus)
part('Q0', DPAK, 'AOD4185', 'C400894', 18.56, 42.5, 270, {1:'RP_G', 2:'V12_FU', 3:'V12_F'})
part('D5', SOD123, 'BZT52C15', 'C2104', 22.2, 33.5, 270, {1:'V12_F', 2:'RP_G'})        # pad 1 = cathode
part('R7', R0805, '10k', 'C17414', 23.6, 38.0, 90, {1:'GND', 2:'RP_G'})
# Q1: main switch, on while the Pololu output (POL_EN) is high
part('Q1', DPAK, 'AOD4185', 'C400894', 14.0, 27.5, 90, {1:'MAIN_G', 2:'V12_SW', 3:'V12_F'})
part('R1', R0805, '22k', 'C17560', 8.0, 38.5, 0, {1:'V12_F', 2:'MAIN_G'})
part('C2', C0805, '1uF 25V', 'C28323', 8.0, 41.5, 0, {1:'V12_F', 2:'MAIN_G'})
part('R2', R0805, '10k', 'C17414', 4.0, 35.0, 90, {1:'MAIN_G', 2:'MAIN_C'})
part('Q2', SOT23, 'MMBT3904', 'C20526', 4.5, 29.0, 90, {1:'MAIN_B', 2:'GND', 3:'MAIN_C'})
part('R3', R0805, '22k', 'C17560', 3.0, 21.0, 90, {1:'POL_EN', 2:'MAIN_B'})
part('R4', R0805, '47k', 'C17713', 6.5, 21.0, 90, {1:'MAIN_B', 2:'GND'})
part('D1', SMA, 'SMAJ15A', 'C148216', 7.0, 47.0, 0, {1:'V12_F', 2:'GND'})             # pad 1 = cathode
part('C1', C0805, '22uF 25V', 'C45783', 7.0, 51.0, 0, {1:'V12_F', 2:'GND'})
# switched-bus capacitors and indicator
part('C3', C0805, '22uF 25V', 'C45783', 19.5, 27.5, 90, {1:'V12_SW', 2:'GND'})
part('C4', C0805, '22uF 25V', 'C45783', 22.0, 27.5, 90, {1:'V12_SW', 2:'GND'})
part('R5', R0805, '2.2k', 'C17520', 8.5, 15.5, 0, {1:'LED_SW_A', 2:'V12_SW'})
part('D2', LED0805, 'green', 'C2297', 5.0, 15.5, 0, {1:'GND', 2:'LED_SW_A'})

# ---------------------------------------------------------------- top connectors
part('J2', TB3, 'Pololu VIN GND VOUT', None, 23.0, 6.5, 180, {1:'V12_F', 2:'GND', 3:'POL_EN'})
part('J3', TB2, 'E-stop loop', None, 40.0, 6.5, 180, {1:'EST_OUT', 2:'COIL_IN'})
part('J4', ('Connector_IDC', 'IDC-Header_2x05_P2.54mm_Vertical'), 'Control from carrier J13 (IDC 10)', None, 64.0, 8.0, 90,
     {1:'EN_CONT', 2:'GND', 3:'EN_PRE', 4:'GND', 5:'EN_PI', 6:'EN_LIDAR', 7:'EN_LIGHT', 8:'EN_AUX1', 9:'EN_AUX2', 10:'GND'})

# ---------------------------------------------------------------- output channels
CH = [('CONT', '5A', True), ('PRE', None, True), ('PI', '5A', True), ('LIDAR', '2A', True),
      ('LIGHT', '5A', True), ('AUX1', '5A', True), ('AUX2', '5A', True), ('NET', '2A', False)]
fnum = 2
COLS = []
VIA_OUT = []
YF, YQ, YT = 20.5, 39.5, 79.5          # fuse pin-1 row, FET centre, output terminal row
for k, (name, frate, fet) in enumerate(CH):
    xk = 28.0 + 11.5 * k; c = xk + 2.54; COLS.append((name, c))
    out = 'NET_OUT' if name == 'NET' else f'O_{name}'
    src = 'COIL_IN' if name in ('CONT', 'PRE') else f'S_{name}'
    if frate:
        p2 = 'EST_OUT' if name == 'CONT' else ('NET_OUT' if name == 'NET' else src)
        part(f'F{fnum}', FUSE, f'{name} {frate}', None, c + 1.7, YF, 270, {1:'V12_SW', 2:p2}); fnum += 1
    part(f'J{10+k}', TB2, f'OUT {name}', None, xk, YT, 0, {1:'GND', 2:out})
    part(f'R{50+k}', R0805, '2.2k', 'C17520', c + 5.0, 55.0, 90, {1:f'LEDA_{name}', 2:out})
    part(f'D{10+k}', LED0805, 'green', 'C2297', c + 5.0, 59.0, 90, {1:'GND', 2:f'LEDA_{name}'})
    # output copper strip down to the terminal
    zone(out, c + 1.3, (29.0 if not fet else 38.9), c + 3.6, YT, (0, 1))
    VIA_OUT.extend((out, c + 2.45, y) for y in (45.0, 52.0, 62.0, 72.0))
    if not fet:
        continue
    g, b, cc, en = f'G_{name}', f'B_{name}', f'C_{name}', f'EN_{name}'
    part(f'Q{10+k}', SO8, 'AO4407A', 'C16072', c, YQ, 270, {1:src, 2:src, 3:src, 4:g, 5:out, 6:out, 7:out, 8:out})
    part(f'R{30+k}', R0805, '22k', 'C17560', c - 4.3, 36.5, 90, {1:g, 2:src})
    part(f'R{40+k}', R0805, '10k', 'C17414', c - 4.3, 41.5, 90, {1:cc, 2:g})
    part(f'Q{20+k}', SOT23, 'MMBT3904', 'C20526', c - 2.6, 46.5, 0, {1:b, 2:'GND', 3:cc})
    part(f'R{10+k}', R0805, '2.2k', 'C17520', c - 4.3, 51.5, 90, {1:en, 2:b})
    part(f'R{20+k}', R0805, '10k', 'C17414', c - 1.6, 51.5, 90, {1:'GND', 2:b})
    if name == 'CONT':   # zener in series with the freewheel diode: faster contactor release, less arcing
        part(f'D{20+k}', SMA, 'SS34', 'C8678', c - 0.5, 63.5, 180, {1:out, 2:'CONT_FW'})
        part('D27', SMA, 'SMAJ10A', 'C841114', c - 2.5, 69.0, 90, {1:'GND', 2:'CONT_FW'})   # pad 1 = cathode
        part('D28', SOD123, '1N4148W', 'C81598', c + 5.0, 63.4, 90, {1:f'LEDA_{name}', 2:'GND'})   # keeps the LED's reverse voltage at 0.7 V when the coil swings negative
    else:
        part(f'D{20+k}', SMA, 'SS34', 'C8678', c - 0.5, 66.0, 180, {1:out, 2:'GND'})
    zone(out, c - 2.3, YQ + 1.9, c + 3.6, YQ + 4.2)                 # drain pins
    if src.startswith('S_'):
        zone(src, c - 1.2, YF + 8.5, c + 3.2, YQ - 1.4)            # fuse pin 2 to source pins

# ---------------------------------------------------------------- 5 V for the carrier
cl = 28.0 + 11.5 * 8 + 2.54        # 122.54
part(f'F{fnum}', FUSE, 'LOGIC 2A', None, cl + 1.7, YF, 270, {1:'V12_SW', 2:'LOGIC_IN'})
part('U1', ('Converter_DCDC', 'Converter_DCDC_RECOM_R-78E-0.5_THT'), 'K7805-2000R3', None, 127.3, 41.0, 270,   # pads only; body outline redrawn for the Mornsun K78 in mkboard.py
     {1:'LOGIC_IN', 2:'GND', 3:'+5V'})
part('C5', C0805, '22uF 25V', 'C45783', 118.2, 40.5, 90, {1:'LOGIC_IN', 2:'GND'})
part('C6', C0805, '22uF 25V', 'C45783', 118.2, 47.0, 90, {1:'+5V', 2:'GND'})
part('J5', ('Connector_JST','JST_PH_B2B-PH-K_1x02_P2.00mm_Vertical'), '5V to carrier J11 (JST PH)', None, 120.5, 72.0, 0, {1:'+5V', 2:'GND'})
part('R6', R0805, '1k', 'C17513', 124.0, 54.0, 90, {1:'LED_5V_A', 2:'+5V'})
part('D3', LED0805, 'green', 'C2297', 124.0, 58.0, 90, {1:'GND', 2:'LED_5V_A'})

for i, (x, y) in enumerate([(3.5, 3.5), (W - 3.5, 3.5), (3.5, H - 3.5), (W - 3.5, H - 3.5)]):
    part(f'H{i+1}', ('MountingHole', 'MountingHole_3.2mm_M3'), 'M3', None, x, y, 0, {})

# ---------------------------------------------------------------- power copper
zone('V12_IN', 9.4, 59.0, 23.0, 64.5, (0, 1))
zone('V12_IN', 9.4, 59.0, 15.0, 70.5, (0, 1))
zone('V12_FU', 11.0, 40.1, 24.6, 54.5, (0, 1))
zone('V12_F', 12.9, 31.5, 19.6, 38.6, (0, 1))
zone('V12_SW', 10.6, 13.2, W - 3.0, 23.6)                     # bus across all fuse inputs
zone('V12_SW', 10.6, 13.2, 17.4, 29.9)                        # down to Q1's tab
SKIP_ROUTE = ['GND']
NET_W = {'V12_F': 1.0, 'V12_SW': 1.0, 'V12_IN': 2.0, 'V12_FU': 2.0, 'EST_OUT': 1.5, 'COIL_IN': 1.5, 'CONT_FW': 1.0,
         'LOGIC_IN': 0.8, '+5V': 0.8, 'GND': 0.5, 'POL_EN': 0.3}
ANT_KEEPOUT = None
zone('V12_SW', 10.6, 13.2, 17.4, 29.9, (1,))                  # bottom copper under Q1 for heat spreading
# thermal vias beside the DPAK tabs (net, x, y)
VIAS = [('V12_SW', x, y) for x in (11.6, 13.0, 14.4, 15.8, 17.0) for y in (19.5, 20.9)] + \
       [('V12_F', x, 37.4) for x in (13.6, 15.0, 17.6, 19.0)] + \
       [('V12_FU', x, 48.6) for x in (12.0, 13.4, 14.8)] + [('V12_FU', x, 53.6) for x in (12.0, 13.4, 14.8, 16.2)] + \
       [('V12_FU', 23.6, y) for y in (41.4, 42.8, 44.2, 45.6, 47.0, 48.4)] + \
       [('V12_IN', x, 61.0) for x in (10.8, 12.4, 14.0)] + [('V12_IN', 10.4, y) for y in (63.0, 64.6)] + VIA_OUT
