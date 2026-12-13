# Rover carrier board RCB-1 Rev 3: parts, nets and placement (mm, origin top-left).
W, H = 110.0, 100.0
L = '/usr/share/kicad/footprints/'
R0805 = ('Resistor_SMD', 'R_0805_2012Metric')
C0805 = ('Capacitor_SMD', 'C_0805_2012Metric')
LED0805 = ('LED_SMD', 'LED_0805_2012Metric')
SOT23 = ('Package_TO_SOT_SMD', 'SOT-23')
XH = lambda n: ('Connector_JST', f'JST_XH_B{n}B-XH-A_1x{n:02d}_P2.50mm_Vertical')

# ref: (lib, fp, value, lcsc, x, y, rot, {pad: net})
P = {}
def part(ref, fp, val, lcsc, x, y, rot, nets):
    P[ref] = dict(lib=fp[0], fp=fp[1], val=val, lcsc=lcsc, x=x, y=y, rot=rot, nets={str(k): v for k, v in nets.items()})

# ---- ESP32-S3-ETH sockets. RJ45 end points off the top edge.
# East column = module pins 1..20 (top to bottom); west column = module pins 40..21.
east = {1:None,2:'VSYS',3:'GND',4:None,5:'+3V3',6:'ESTOP',7:'SPD_FR',8:'GND',9:'SPD_RL',10:'SPD_RR',11:'RUN',
        12:'SPD_FL',13:'GND',14:'DIR_L_IN',15:'IBUS',16:'VBAT_ADC',17:'IO0',18:'GND',19:'DIR_R_IN',20:'IO43'}
west_mod = {40:None,39:None,38:'GND',37:None,36:None,35:None,34:'PWM_FL_IN',33:'GND',32:'PWM_RL_IN',31:'PWM_FR_IN',
            30:'PWM_RR_IN',29:'PWR_OFF',28:'GND',27:'BRK_L_IN',26:'BRK_R_IN',25:'SDA',24:'SCL',23:'GND',22:None,21:None}
MX_W, MX_E, MY = 9.0, 9.0 + 17.78, 6.0
part('J1', ('Connector_PinSocket_2.54mm','PinSocket_1x20_P2.54mm_Vertical'), 'ESP32 pins 1-20', None, MX_E, MY, 0,
     {k: v for k, v in east.items() if v})
part('J2', ('Connector_PinSocket_2.54mm','PinSocket_1x20_P2.54mm_Vertical'), 'ESP32 pins 40-21', None, MX_W, MY, 0,
     {k: west_mod[41-k] for k in range(1, 21) if west_mod[41-k]})

# ---- 74HCT245 buffer, A side west, B side east, 100R series on every output
part('U2', ('Package_SO','SOIC-20W_7.5x12.8mm_P1.27mm'), '74HCT245D', 'C5979', 82.0, 32.0, 0,
     {1:'+5V',2:'PWM_FL_IN',3:'PWM_RL_IN',4:'PWM_FR_IN',5:'PWM_RR_IN',6:'DIR_L_IN',7:'DIR_R_IN',8:'BRK_L_IN',9:'BRK_R_IN',10:'GND',
      11:'BRK_R_B',12:'BRK_L_B',13:'DIR_R_B',14:'DIR_L_B',15:'PWM_RR_B',16:'PWM_FR_B',17:'PWM_RL_B',18:'PWM_FL_B',19:'GND',20:'+5V'})
for i, n in enumerate(['PWM_FL','PWM_RL','PWM_FR','PWM_RR','DIR_L','DIR_R','BRK_L','BRK_R']):
    part(f'R{47+i}', R0805, '100', 'C17408', 91.0, 25.5 + i*2.3, 0, {1:n+'_B', 2:n})
part('C1', C0805, '100nF', 'C49678', 86.0, 24.0, 0, {1:'+5V',2:'GND'})
for i, n in enumerate(['PWM_FL_IN','PWM_RL_IN','PWM_FR_IN','PWM_RR_IN','DIR_L_IN','DIR_R_IN','BRK_L_IN','BRK_R_IN']):
    part(f'R{i+1}', R0805, '10k', 'C17414', 71.0, 26.5 + i*2.4, 180, {1:n, 2:'GND'})

# ---- controller connectors on the east edge (pins run upwards from pin 1)
CX = 105.5
for k, (w, side, y1) in enumerate([('FL','L',21.0),('RL','L',38.0),('FR','R',55.0),('RR','R',72.0)]):
    part(f'J{3+k}', XH(5), f'Controller {w}', None, CX, y1, 90,
         {1:f'PWM_{w}', 2:f'SPD_{w}_5V', 3:'GND', 4:f'DIR_{side}', 5:f'BRK_{side}'})
    part(f'R{9+2*k}', R0805, '10k', 'C17414', 97.0, y1 - 2.5, 180, {1:f'SPD_{w}_5V', 2:f'SPD_{w}'})
    part(f'R{10+2*k}', R0805, '15k', 'C17475', 97.0, y1 - 5.0, 0, {1:f'SPD_{w}', 2:'GND'})

# ---- MCP23017 #1 (0x20): panel and aux IO
part('U3', ('Package_SO','SOIC-28W_7.5x17.9mm_P1.27mm'), 'MCP23017-E/SO', 'C47023', 72.0, 58.0, 270,
     {1:'CONTACTOR',2:'PI_EN',3:'LIDAR_EN',4:'LIGHT_EN',5:'AUX1_EN',6:'AUX2_EN',7:'LEDG_DRV',8:'LEDR_DRV',9:'+3V3',10:'GND',
      12:'SCL',13:'SDA',15:'GND',16:'GND',17:'GND',18:'MCP_RST',21:'BTN_SENSE',22:'MODE_SA',23:'MODE_PI',24:'BUMP_F',
      25:'BUMP_R',26:'OFF_BTN',27:'BUZZ_DRV',28:'PRECHARGE'})
part('C7', C0805, '100nF', 'C49678', 70.1, 50.5, 0, {1:'+3V3',2:'GND'})
part('R26', R0805, '1k', 'C17513', 67.55, 66.5, 90, {1:'MCP_RST',2:'RUN'})   # both MCPs reset with the ESP32 (EN)
for i, n in enumerate(['CONTACTOR','PRECHARGE','PI_EN','LIDAR_EN','LIGHT_EN','AUX1_EN','AUX2_EN']):
    part(f'R{40+i}', R0805, '1k', 'C17513', 100.0 - i*3.6, 13.5, 0, {1:n, 2:n + '_J'})   # series: a shorted cable line can't overload the MCP23017

# ---- MCP23017 #2 (0x21): 16 spare IO on a 2x10 header
part('U5', ('Package_SO','SOIC-28W_7.5x17.9mm_P1.27mm'), 'MCP23017-E/SO', 'C47023', 40.0, 67.0, 90,
     {**{i+1: f'EXP_B{i}' for i in range(8)}, 9:'+3V3', 10:'GND', 12:'SCL', 13:'SDA', 15:'+3V3', 16:'GND', 17:'GND', 18:'MCP_RST',
      **{21+i: f'EXP_A{i}' for i in range(8)}})
part('C17', C0805, '100nF', 'C49678', 50.8, 70.8, 90, {1:'+3V3', 2:'GND'})
part('J18', ('Connector_IDC','IDC-Header_2x10_P2.54mm_Vertical'), 'Expansion IO (shrouded)', None, 23.0, 79.5, 90,
     {1:'+3V3', 2:'GND', 19:'+5V', 20:'GND', **{3+i: f'EXP_A{i}' for i in range(8)}, **{11+i: f'EXP_B{i}' for i in range(8)}})

# ---- south edge connectors (pin row 4.5 mm from the edge)
SY = H - 4.5
part('J9',  ('Connector_JST','JST_VH_B2P-VH_1x02_P3.96mm_Vertical'), 'VBAT sense (JST VH, unique)', None, 15.0, SY - 0.1, 180, {1:'VBAT_IN', 2:'GND'})
part('J8',  XH(3), 'i-BUS', None, 21.5, SY, 0, {1:'+5V', 2:'GND', 3:'IBUS_EXT'})
part('J7',  XH(5), 'E-stop, bumpers', None, 33.0, SY, 0, {1:'ESTOP_EXT', 2:'GND', 3:'BUMP_F_EXT', 4:'BUMP_R_EXT', 5:'GND'})
part('J14', XH(8), 'NTC 1-4', None, 49.0, SY, 0, {1:'NTC1',2:'GND',3:'NTC2',4:'GND',5:'NTC3',6:'GND',7:'NTC4',8:'GND'})
part('J12', XH(8), 'Panel', None, 74.0, SY, 0,
     {1:'MODE_SA_EXT',2:'MODE_PI_EXT',3:'OFF_EXT',4:'GND',5:'LAMP_G_EXT',6:'LAMP_R_EXT',7:'+5V',8:'GND'})
part('J13', ('Connector_IDC','IDC-Header_2x05_P2.54mm_Vertical'), 'To power board J4 (IDC 10)', None, 83.0, 7.5, 90,
     {1:'CONTACTOR_J',2:'GND',3:'PRECHARGE_J',4:'GND',5:'PI_EN_J',6:'LIDAR_EN_J',7:'LIGHT_EN_J',8:'AUX1_EN_J',9:'AUX2_EN_J',10:'GND'})   # mirrored cable: CONT/PRE land on GND

# ---- west edge: 5 V in, spare analog inputs
part('J11', ('Connector_JST','JST_PH_B2B-PH-K_1x02_P2.00mm_Vertical'), '5V in (JST PH, unique)', None, 3.5, 68.0, 90, {1:'+5V_IN', 2:'GND'})
part('Q4', SOT23, 'AO3401A', 'C15127', 13.5, 69.2, 0, {1:'GND', 2:'+5V', 3:'+5V_IN'})   # reverse-polarity P-FET: D = input, S = rail
part('J19', XH(6), 'Analog in 0-3.3V', None, 3.5, 90.0, 90, {1:'AN0_EXT',2:'AN1_EXT',3:'AN2_EXT',4:'AN3_EXT',5:'+3V3',6:'GND'})

# ---- power entry
part('D2', ('Diode_SMD','D_SOD-123'), 'B5819W', 'C8598', 10.0, 64.0, 90, {1:'VSYS', 2:'+5V'})   # pad 1 = cathode
part('C4', C0805, '10uF', 'C15850', 10.0, 68.5, 90, {1:'+5V', 2:'GND'})
part('C6', C0805, '10uF', 'C15850', 30.5, 19.0, 90, {1:'+3V3', 2:'GND'})
part('D3', LED0805, 'green', 'C2297', 14.0, 61.5, 0, {1:'LED_PWR_K', 2:'+5V'})
part('R25', R0805, '1k', 'C17513', 17.5, 61.5, 0, {1:'LED_PWR_K', 2:'GND'})

# ---- ADS1115 #2 (0x49): spare analog inputs with 1k / 100 nF filters
part('U6', ('Package_SO','MSOP-10_3x3mm_P0.5mm'), 'ADS1115IDGSR', 'C37593', 14.0, 74.0, 0,
     {1:'+3V3',2:'GND',3:'GND',4:'AN0',5:'AN1',6:'AN2',7:'AN3',8:'+3V3',9:'SDA',10:'SCL'})
part('C18', C0805, '100nF', 'C49678', 18.5, 71.0, 90, {1:'+3V3', 2:'GND'})
for i in range(4):
    y = 88.5 - 2.5 * i
    part(f'R{60+i}', R0805, '4.7k', 'C17673', 9.5, y, 0, {1:f'AN{i}_EXT', 2:f'AN{i}'})
    part(f'C{13+i}', C0805, '100nF', 'C49678', 13.0, y, 0, {1:f'AN{i}', 2:'GND'})

# ---- battery sense divider (42 V on J9 pin 1 only)
part('R21', R0805, '200k', 'C17539', 20.5, 90.5, 0, {1:'VBAT_IN', 2:'VBAT_ADC'})
part('R22', R0805, '10k', 'C17414', 20.5, 88.0, 0, {1:'VBAT_ADC', 2:'GND'})
part('C3',  C0805, '100nF', 'C49678', 20.5, 85.5, 0, {1:'VBAT_ADC', 2:'GND'})
# ---- i-BUS series resistor
part('R20', R0805, '1k', 'C17513', 24.0, 87.0, 90, {1:'IBUS_EXT', 2:'IBUS'})
# ---- E-stop and bumpers
part('R17', R0805, '10k', 'C17414', 35.0, 87.0, 90, {1:'ESTOP', 2:'+3V3'})
part('R39', R0805, '1k', 'C17513', 31.5, 87.0, 90, {1:'ESTOP_EXT', 2:'ESTOP'})
part('C2',  C0805, '100nF', 'C49678', 38.0, 87.0, 90, {1:'ESTOP', 2:'GND'})
part('R18', R0805, '1k', 'C17513', 41.0, 87.0, 90, {1:'BUMP_F_EXT', 2:'BUMP_F'})
part('R19', R0805, '1k', 'C17513', 44.0, 87.0, 90, {1:'BUMP_R_EXT', 2:'BUMP_R'})
# ---- Pololu: OFF pull-down, button sense diode, on-board ON button
part('J10', XH(3), 'Pololu A/OFF', None, 74.0, 4.5, 180, {1:'POL_A', 2:'PWR_OFF', 3:'GND'})
part('R24', R0805, '10k', 'C17414', 71.0, 10.0, 0, {1:'PWR_OFF', 2:'GND'})
part('D1', ('Diode_SMD','D_SOD-123'), '1N4148W', 'C81598', 66.0, 10.0, 0, {1:'POL_A', 2:'BTN_SENSE'})
part('SW1', ('Button_Switch_THT','SW_PUSH_6mm'), 'ON (on-board)', None, 59.0, 13.0, 0, {1:'POL_A', 2:'GND'})
# ---- panel: mode and OFF inputs (1k series), lamp drivers, on-board LEDs and OFF button
part('R27', R0805, '1k', 'C17513', 74.0, 89.0, 90, {1:'MODE_SA_EXT', 2:'MODE_SA'})
part('R28', R0805, '1k', 'C17513', 77.0, 89.0, 90, {1:'MODE_PI_EXT', 2:'MODE_PI'})
part('R55', R0805, '1k', 'C17513', 80.0, 89.0, 90, {1:'OFF_EXT', 2:'OFF_BTN'})
part('SW2', ('Button_Switch_THT','SW_PUSH_6mm'), 'OFF (on-board)', None, 64.0, 77.5, 0, {1:'OFF_BTN', 2:'GND'})
part('R29', R0805, '1k', 'C17513', 82.5, 83.0, 90, {1:'LEDG_DRV', 2:'LG_B'})
part('R56', R0805, '10k', 'C17414', 85.0, 83.0, 90, {1:'LG_B', 2:'GND'})
part('R30', R0805, '1k', 'C17513', 88.0, 83.0, 90, {1:'LEDR_DRV', 2:'LR_B'})
part('R57', R0805, '10k', 'C17414', 90.5, 83.0, 90, {1:'LR_B', 2:'GND'})
part('Q2', SOT23, 'S8050', 'C2146', 84.0, 88.0, 0, {1:'LG_B', 2:'GND', 3:'LAMP_G'})
part('Q3', SOT23, 'S8050', 'C2146', 89.0, 88.0, 0, {1:'LR_B', 2:'GND', 3:'LAMP_R'})
part('R64', ('Resistor_SMD','R_1206_3216Metric'), '100 1/4W', 'C17901', 93.9, 82.0, 0, {1:'LAMP_G_EXT', 2:'LAMP_G'})
part('R65', ('Resistor_SMD','R_1206_3216Metric'), '100 1/4W', 'C17901', 93.9, 84.6, 0, {1:'LAMP_R_EXT', 2:'LAMP_R'})
part('R58', R0805, '1k', 'C17513', 98.0, 81.5, 0, {1:'+5V', 2:'LEDG_A'})
part('D5', LED0805, 'green', 'C2297', 98.0, 79.0, 180, {1:'LAMP_G', 2:'LEDG_A'})
part('R59', R0805, '1k', 'C17513', 98.0, 88.0, 0, {1:'+5V', 2:'LEDR_A'})
part('D6', LED0805, 'red', 'C84256', 98.0, 85.5, 180, {1:'LAMP_R', 2:'LEDR_A'})
# ---- buzzer
part('BZ1', ('Buzzer_Beeper','Buzzer_12x9.5RM7.6'), 'active 5V 12mm', None, 38.0, 48.0, 0, {1:'+5V', 2:'BUZZ_C'})
part('Q1', SOT23, 'S8050', 'C2146', 52.0, 47.0, 0, {1:'BUZZ_B', 2:'GND', 3:'BUZZ_C'})
part('R31', R0805, '1k', 'C17513', 56.0, 47.0, 90, {1:'BUZZ_DRV', 2:'BUZZ_B'})
part('R32', R0805, '10k', 'C17414', 52.0, 51.0, 0, {1:'BUZZ_B', 2:'GND'})
part('D4', ('Diode_SMD','D_SOD-123'), '1N4148W', 'C81598', 49.0, 56.5, 0, {1:'+5V', 2:'BUZZ_C'})
# ---- ADS1115 #1 (0x48) and NTC inputs
part('U4', ('Package_SO','MSOP-10_3x3mm_P0.5mm'), 'ADS1115IDGSR', 'C37593', 56.5, 79.0, 0,
     {1:'GND',2:'GND',3:'GND',4:'NTC1',5:'NTC2',6:'NTC3',7:'NTC4',8:'+3V3',9:'SDA',10:'SCL'})
part('C8', C0805, '100nF', 'C49678', 60.6, 75.0, 90, {1:'+3V3', 2:'GND'})
for i in range(4):
    x = 49.0 + i*5.0
    part(f'R{33+i}', R0805, '10k', 'C17414', x, 86.0, 90, {1:f'NTC{i+1}', 2:'+3V3'})
    part(f'C{9+i}', C0805, '100nF', 'C49678', x + 1.25, 90.6, 0, {1:f'NTC{i+1}', 2:'GND'})
# ---- I2C pull-ups, four I2C connectors, IMU socket
part('R37', R0805, '4.7k', 'C17673', 31.5, 11.0, 0, {1:'SDA', 2:'+3V3'})
part('R38', R0805, '4.7k', 'C17673', 31.5, 13.5, 0, {1:'SCL', 2:'+3V3'})
I2C = {1:'GND', 2:'+3V3', 3:'SCL', 4:'SDA'}
part('J15', XH(4), 'I2C: OLED', None, 45.5, 4.5, 180, I2C)
part('J16', XH(4), 'I2C: INA228', None, 61.5, 4.5, 180, I2C)
part('J20', XH(4), 'I2C: spare', None, 56.0, 69.0, 0, I2C)
part('J21', XH(4), 'I2C: spare', None, 45.5, 16.0, 180, I2C)
part('J17', ('Connector_PinSocket_2.54mm','PinSocket_1x08_P2.54mm_Vertical'), 'GY-521 IMU', None, 40.0, 24.0, 90,
     {1:'+3V3', 2:'GND', 3:'SCL', 4:'SDA'})
# ---- header for the two leftover ESP32 pins (fitted by JLCPCB in the _with_THT files)
part('J22', ('Connector_PinHeader_2.54mm','PinHeader_1x03_P2.54mm_Vertical'), 'IO0 IO43 GND', None, 31.0, 46.5, 0,
     {1:'IO0', 2:'IO43', 3:'GND'})
# ---- mounting holes
for i, (x, y) in enumerate([(3.5, 3.5), (106.5, 3.5), (3.5, 96.5), (106.5, 96.5)]):
    part(f'H{i+1}', ('MountingHole','MountingHole_3.2mm_M3'), 'M3', None, x, y, 0, {})

NET_W = {'+5V': 0.5, '+5V_IN': 0.5, 'VSYS': 0.5, '+3V3': 0.25, 'GND': 0.5}

ANT_KEEPOUT = (4.0, 50.6, 26.0, 60.0)   # module antenna end, both corners
