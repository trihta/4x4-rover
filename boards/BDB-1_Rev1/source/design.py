# Rover battery distribution board BDB-1 Rev 1 (42 V side). mm, origin top-left.
# Main path stays on bolted cables: battery -> MIDI 40 A -> isolator -> 50 A shunt -> contactor.
# This board: contactor output (BUS) on an M5 stud -> 4 x 15 A (58 V) fuses -> 4 controller terminals.
# Battery minus on a second M5 stud -> GND copper -> all minus terminals.
# A fused tap from the contactor's battery side (BAT_IN, J3) feeds the 12 V converter (F5 7.5 A)
# and, through F6 2 A, the precharge P-FET + 2 x 22 ohm 5 W cement resistors (to BUS) and the battery-sense output for carrier J9.
W, H = 130.0, 78.0
L = '/usr/share/kicad/footprints/'
R0805 = ('Resistor_SMD', 'R_0805_2012Metric')
RAX = ('Resistor_THT', 'R_Axial_Power_L25.0mm_W9.0mm_P27.94mm')
LED0805 = ('LED_SMD', 'LED_0805_2012Metric')
SOT23 = ('Package_TO_SOT_SMD', 'SOT-23')
SMC = ('Diode_SMD', 'D_SMC')
SOD123 = ('Diode_SMD', 'D_SOD-123')
DPAK = ('Package_TO_SOT_SMD', 'TO-252-2')
FUSE = ('Fuse', 'Fuseholder_Blade_Mini_Keystone_3568')
TB2 = ('TerminalBlock_Phoenix', 'TerminalBlock_Phoenix_MKDS-1,5-2-5.08_1x02_P5.08mm_Horizontal')
VH2 = ('Connector_JST', 'JST_VH_B2P-VH_1x02_P3.96mm_Vertical')
STUD = ('@STUD', 'XFCN_T54105100-1050_M5')    # built in mkboard.py from the XFCN drawing

FH = 'C19727305'      # XF-508P-B-B mini blade holder (Keystone 3568 footprint), 15 A
TBL = 'C5183929'      # Phoenix MKDS 1,5/2-5,08, 17.5 A
P = {}
def part(ref, fp, val, lcsc, x, y, rot, nets):
    P[ref] = dict(lib=fp[0], fp=fp[1], val=val, lcsc=lcsc, x=x, y=y, rot=rot, nets={str(k): v for k, v in nets.items()})

ZONES = []   # (net, [layers], (x0, y0, x1, y1))
def zone(net, x0, y0, x1, y1, layers=(0, 1)): ZONES.append((net, list(layers), (x0, y0, x1, y1)))
VIAS = []

YF, YT = 9.0, 72.5          # fuse pin-1 row (pin 2 row = YF + 9.92), output terminal row
YS = 45.0                    # below this the bottom layer is one unbroken ground plane
# ---------------------------------------------------------------- studs (centre top / centre bottom)
part('J1', STUD, 'M5 stud BUS+ (contactor out)', 'C2689193', 44.0, 12.5, 0, {1: 'BUS'})
part('J2', STUD, 'M5 stud BAT- (battery minus)', 'C2689193', 44.0, 66.5, 0, {1: 'GND'})

# ---------------------------------------------------------------- 4 controller branches
# Fuse at rotation 270 sits centred on c: pin 1 pair at (c -/+ 1.7, YF), pin 2 pair at (c -/+ 1.7, YF + 9.92).
# Terminal pins: GND at c - 2.54, OUT at c + 2.54.
COLS = []
for k, c in enumerate((14.0, 28.0, 58.0, 72.0)):
    name = ('M1', 'M2', 'M3', 'M4')[k]; out = f'O_{name}'; COLS.append((name, c))
    part(f'F{k+1}', FUSE, f'{name} 15A', FH, c + 1.7, YF, 270, {1: 'BUS', 2: out})
    part(f'J{11+k}', TB2, f'OUT {name}', TBL, c - 2.54, YT, 0, {1: 'GND', 2: out})
    zone(out, c - 3.2, 17.0, c + 4.2, YS, (0, 1))                         # both layers under and below the fuse
    zone(out, c - 0.6, YS - 2.0, c + (8.4 if name == 'M2' else 9.0), YT + 1.8, (0,))   # top only across the ground band
    VIAS.extend((out, c + dx, y) for dx in (-1.8, 2.2) for y in (24.0, 29.0, 34.0, 39.0, 43.0))
# ---------------------------------------------------------------- 12 V converter feed (battery side of the contactor, always live)
c5 = 88.0
part('F5', FUSE, 'CONV 7.5A', FH, c5 + 1.7, YF, 270, {1: 'BAT_IN', 2: 'CONV_P'})
part('J15', TB2, 'OUT CONV', TBL, c5 - 2.54, YT, 0, {1: 'GND', 2: 'CONV_P'})
zone('CONV_P', c5 - 3.2, 17.0, c5 + 4.2, 23.0, (0, 1))
zone('CONV_P', c5 - 0.4, 21.0, c5 + 4.4, YT + 1.8, (0,))
VIAS.extend(('CONV_P', c5 + dx, 21.2) for dx in (-1.8, 2.2))
COLS.append(('CONV', c5))
# ---------------------------------------------------------------- BAT_IN input, precharge and battery sense (F6 2 A)
c6 = 100.0
part('F6', FUSE, 'PRE 2A', FH, c6 + 1.7, YF, 270, {1: 'BAT_IN', 2: 'BAT_F'})
part('J3', TB2, 'BAT+ in (contactor battery side)', TBL, 123.0, 20.0, 90, {1: 'BAT_IN', 2: 'BAT_IN'})
zone('BAT_IN', 84.0, 4.5, 120.5, 13.0, (0, 1))      # >= 6 mm from the H2 screw centre
zone('BAT_IN', 117.0, 10.0, 128.0, 22.5, (0, 1))
VIAS.extend(('BAT_IN', x, y) for x in (93.0, 95.0, 107.0, 110.0, 113.0, 116.0) for y in (5.8, 12.0))
zone('BAT_F', c6 - 3.2, 17.0, c6 + 3.2, 21.0, (0,))
# P-FET high-side switch: source = BAT_F, drain (tab) = PRE_D. On while PRE_CMD (12 V from PDB J11 +, through the E-stop) is high.
part('Q1', DPAK, 'IRFR5410 -100V', 'C3018', 105.0, 34.0, 270, {1: 'PRE_G', 2: 'PRE_D', 3: 'BAT_F'})
part('R1', R0805, '47k', 'C17713', 111.0, 25.5, 0, {1: 'BAT_F', 2: 'PRE_G'})          # gate off when Q2 is off
part('D1', SOD123, 'BZT52C15', 'C2104', 111.0, 28.5, 0, {1: 'BAT_F', 2: 'PRE_G'})     # pad 1 = cathode; clamps Vgs at -15 V
part('R2', R0805, '22k', 'C17560', 113.5, 33.0, 90, {1: 'PRE_C', 2: 'PRE_G'})
part('Q2', SOT23, 'MMBT5551', 'C2145', 113.5, 38.5, 270, {1: 'PRE_B', 2: 'GND', 3: 'PRE_C'})   # 160 V NPN
part('R3', R0805, '22k', 'C17560', 113.5, 44.5, 0, {1: 'PRE_B', 2: 'PRE_CMD'})
part('R4', R0805, '47k', 'C17713', 110.0, 42.0, 90, {1: 'GND', 2: 'PRE_B'})
part('J5', TB2, 'PRE 12V from PDB J11 +', TBL, 123.0, 36.0, 90, {1: 'PRE_CMD', 2: 'PRE_CMD'})   # both positions: either one works
# 2 x 22 ohm 5 W cement in series (44 ohm): <1 A, 20 W peak each for a fraction of a second. Placed next to the BUS stud so that
# the only unfused precharge copper (R6 top pad) is a few mm long; the long run back to Q1 is PRE_D, behind F6.
# Rotation 90: pad 1 at the bottom (y), pad 2 at the top (y - 27.94).
part('R5', RAX, '22R 5W cement', 'C334297', 52.0, 58.0, 90, {1: 'PRE_D', 2: 'PRE_M'})
part('R6', RAX, '22R 5W cement', 'C334297', 41.0, 58.0, 90, {1: 'PRE_M', 2: 'BUS'})
zone('BUS', 37.0, 20.0, 43.0, 31.6, (0, 1))      # finger from the stud area to R6 pad 2
part('J6', VH2, 'VBAT to carrier J9 (VH)', 'C160315', 123.0, 47.0, 90, {1: 'BAT_F'})      # pin 2 not connected
# indicators
part('R7', R0805, '47k', 'C17713', 97.5, 29.0, 90, {1: 'LED_BAT_A', 2: 'BAT_F'})
part('D2', LED0805, 'green', 'C2297', 97.5, 32.5, 90, {1: 'GND', 2: 'LED_BAT_A'})
part('R8', R0805, '47k', 'C17713', 51.5, 22.8, 90, {1: 'LED_BUS_A', 2: 'BUS'})
part('D3', LED0805, 'green', 'C2297', 51.5, 26.3, 90, {1: 'GND', 2: 'LED_BUS_A'})
part('D4', SMC, 'SMCJ43A', 'C3720692', 44.5, 24.6, 0, {1: 'BUS', 2: 'GND'})          # pad 1 = cathode; 1.5 kW, 47.8 V min breakdown

for i, (x, y) in enumerate([(3.5, 3.5), (W - 3.5, 3.5), (3.5, H - 3.5), (W - 3.5, H - 3.5)]):
    part(f'H{i+1}', ('MountingHole', 'MountingHole_3.2mm_M3'), 'M3', None, x, y, 0, {})

# ---------------------------------------------------------------- 40 A copper: BUS across the fuse inputs, both layers
zone('BUS', 9.6, 4.5, 77.5, 13.5, (0, 1))      # >= 6 mm from the H1 screw centre
zone('BUS', 36.0, 4.5, 53.0, 22.5, (0, 1))       # around the BUS stud
VIAS.extend(('BUS', x, y) for x in range(10, 77, 3) for y in (5.6, 12.6) if not (35 <= x <= 54))
VIAS.extend(('BUS', x, y) for (x, y) in [(40.0, 5.8), (44.0, 5.8), (48.0, 5.8), (38.0, 20.5), (41.0, 20.5), (38.0, 27.8)])
zone('GND', 44.0, 23.1, 50.0, 28.3, (0,))      # solid ground under D4 pad 2 (clamp current)
VIAS.extend(('GND', x, 27.5) for x in (45.0, 47.0, 49.0))
SKIP_ROUTE = ['GND']
HOLE_KEEPOUT = 5.5      # no copper within this radius of an M3 screw (washers up to 11 mm)
NET_W = {'BUS': 1.0, 'BAT_IN': 1.5, 'BAT_F': 0.8, 'PRE_D': 0.8, 'PRE_M': 0.8, 'CONV_P': 2.0, 'GND': 0.5}
ANT_KEEPOUT = None
POWER = ['BUS', 'BAT_IN', 'BAT_F', 'CONV_P', 'PRE_D', 'PRE_M']
CLR_HV = 0.4            # router copper clearance on this board (42 V)
ZONE_CLR = 0.6          # pour clearance (IPC-2221 B2, 31-50 V: 0.6 mm)
# studs: thermal spokes so the heavy brass part can be soldered; 4 pads x 4 spokes x 2 mm x 2 layers carry 40 A easily
STUD_SPOKE, STUD_GAP = 2.0, 0.5
