from sheets import sheet1, sheet4
import sys_sheets
from html import escape as E

def table(head, rows, cls=''):
    h = ''.join(f'<th>{E(x)}</th>' for x in head)
    b = ''.join('<tr>' + ''.join(f'<td>{E(str(c))}</td>' for c in r) + '</tr>' for r in rows)
    return f'<div class="tw"><table class="{cls}"><thead><tr>{h}</tr></thead><tbody>{b}</tbody></table></div>'

import rcb_sch, pdb_sch
esp = [('GPIO 38, 39, 40, 41','PWM FL, RL, FR, RR','74HCT245 → ZS-X11H P (10 kHz PWM), carrier J3–J6'),
       ('GPIO 3, 44','DIR_L, DIR_R','74HCT245 → Z/F terminals. GPIO 3 is a strapping pin: 10 k pull-down'),
       ('GPIO 45, 46','BRK_L, BRK_R','74HCT245 → BRAKE, high = brake. Strapping pins: 10 k pull-down, never pull up'),
       ('GPIO 15, 16, 17, 18','SPD_FL … SPD_RR','ZS-X11H S pad via 10 k / 15 k divider'),
       ('GPIO 1','VBAT_ADC','200 k / 10 k divider from J9'),
       ('GPIO 2','IBUS','FS-iA6B i-BUS via 1 k, J8 (phase 2)'),
       ('GPIO 21','ESTOP','E-stop NC 2 to GND via 1 k, 10 k pull-up, J7'),
       ('GPIO 42','PWR_OFF','Pololu OFF pin, 10 k pull-down, J10'),
       ('GPIO 47, 48','SDA, SCL','I²C: 2 × MCP23017, 2 × ADS1115, INA228, OLED, IMU'),
       ('GPIO 0, 43','IO0, IO43','Spare on J22. IO0 is the boot strap'),
       ('GPIO 4–14, 19, 20, 33–37','—','TF card, W5500, USB, PSRAM: not on the header')]
mcp = [('GPA0','in','ON button sense (D1 from the Pololu A pin)'),('GPA1','in','Mode: Standalone'),('GPA2','in','Mode: Pi (neither = RC)'),
       ('GPA3, GPA4','in','Front, rear bumper'),('GPA5','in','OFF button (SW2, panel J12-3)'),('GPA6','out','Buzzer via Q1'),('GPA7','out','Precharge → PDB PRE'),
       ('GPB0','out','Contactor → PDB CONT'),('GPB1, GPB2','out','Pi, LiDAR → PDB PI, LIDAR'),('GPB3','out','Light bar → PDB LIGHT'),
       ('GPB4, GPB5','out','Aux 1, Aux 2 → PDB AUX1, AUX2'),('GPB6, GPB7','out','Green, red: LEDs D5/D6 and panel lamps via Q2/Q3'),
       ('#2 GPA/GPB','in/out','Second MCP23017 (0x21): 16 spare pins on J18')]
fuses = [('F1','50 A MIDI, 58 V DC','10 AWG','Battery path, at the battery'),
         ('F2','10 A MINI 58 V, inline','1.5 mm²','Contactor battery side → BDB-1 J3'),
         ('BDB F1–F4','15 A MINI 58 V (0997015)','14 AWG','One per ZS-X11H, BDB J11–J14'),
         ('BDB F5','7.5 A MINI 58 V','1.5 mm²','12 V converter input, BDB J15'),
         ('BDB F6','2 A MINI 58 V','0.5 mm²','Precharge and battery sense (BDB J6 → RCB J9)'),
         ('PDB F1','7.5 A mini blade','2.5 mm²','12 V converter output into PDB-1'),
         ('PDB F2','3 A','0.75 mm²','Contactor + precharge coils (E-stop loop)'),
         ('PDB F3, F5–F7','5 A','0.75–1 mm²','Pi, light bar, aux 1, aux 2'),
         ('PDB F4, F8, F9','2 A','0.5 mm²','LiDAR, network switch, carrier 5 V'),
         ('—','—','22–24 AWG','All signals')]
parts = [('BT1','36 V 10S Li-ion e-bike pack, BMS ≥ 30 A'),('J1','XT90 connector'),('F1, F2','Fuses, see table'),
         ('S1','Battery isolator switch, ≥ 100 A'),('S2a/S2b','E-stop 22 mm, two NC contacts'),('RS1','Shunt 50 A / 75 mV'),
         ('BDB-1','Battery board: M5 studs, 4 fused controller outputs, converter feed, MOSFET precharge, battery sense'),
         ('K1','Contactor, continuous-duty, 12 V coil, contacts ≥ 48 V DC'),
         ('U1','DC-DC converter, 20–60 V in, 12 V 10 A out'),('U2','Pololu Big Pushbutton Power Switch HP (#2813)'),
         ('PDB-1','Power board: 12 V protection, 8 fused outputs, 5 V for the carrier'),
         ('RCB-1','Carrier board Rev 3 with the Waveshare ESP32-S3-ETH'),
         ('U6–U9','ZS-X11H motor controllers'),('U10','INA228 current monitor (I²C J16)'),
         ('U12','MPU-6050 IMU (GY-521 on J17)'),('U13','SSD1306 OLED (J15)'),('NTC1–NTC4','NTC 10 k B3950 probes (J14)'),
         ('Panel','22 mm: ON, OFF, mode selector, green and red lamps, E-stop'),
         ('U15','5 V 5 A USB-C buck (Pi)'),('U16','Raspberry Pi 5'),('U17','FlySky FS-iA6B receiver'),('U18','Ethernet switch, 12 V'),
         ('U19','Pi Camera Module 3 Wide'),('U20','5 V 1 A buck (LiDAR)'),('U21','LDRobot LD19 LiDAR'),('U22','USB-UART adapter (LiDAR kit)'),
         ('LB1','LED light bar 9–32 V')]

sheets = [('s0','System: block interconnect','Every board and module and the cable between them, with the connector at each end.', sys_sheets.overview()),
          ('s1','System: 42 V power and BDB-1','Battery path, contactor, the battery board circuit (fuses, precharge, sense) and the 12 V converter.', sys_sheets.power()),
          ('p1','PDB-1: input and bus','Power board: reverse protection, main switch, fused 12 V bus, 5 V for the carrier.', pdb_sch.sheet1()),
          ('p2','PDB-1: channels and E-stop','Power board: high-side output channels and the E-stop loop for the coils.', pdb_sch.sheet2()),
          ('ca','Carrier: ESP32 sockets','The ESP32-S3-ETH header pin by pin, power entry.', rcb_sch.sheetA()),
          ('cb','Carrier: motor interface','Level buffer, series resistors and speed dividers for the four ZS-X11H.', rcb_sch.sheetB()),
          ('cc','Carrier: panel and aux IO','MCP23017 #1: buttons, mode switch, bumpers, buzzer, outputs to the power board.', rcb_sch.sheetC()),
          ('cd','Carrier: sensors and power','ADS1115 temperature inputs, I²C connectors, battery sense, E-stop input.', rcb_sch.sheetD()),
          ('ce','Carrier: expansion','Second MCP23017 and ADS1115, panel lamp drivers, on-board buttons and LEDs, spare headers.', rcb_sch.sheetE()),
          ('s4','System: phase 2 and 3','RC receiver, Raspberry Pi, camera, LiDAR, light bar, network.', sheet4())]

css = open('style.css').read()
nav = ''.join(f'<a href="#{k}"><span>{i+1}</span>{E(t)}</a>' for i,(k,t,_,_) in enumerate(sheets))
secs = ''.join(f'<section id="{k}" class="sh"><header><h2><span class="no">Sheet {i+1}</span>{E(t)}</h2><p>{E(d)}</p></header>'
               f'<div class="scroll">{svg}</div></section>' for i,(k,t,d,svg) in enumerate(sheets))
html = f'''<title>Rover Electrical Schematic</title>
<meta name="claude:viewport-fit-sides" content="cover">
<link rel="preconnect" href="https://fonts.googleapis.com"><link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=IBM+Plex+Mono:wght@400;600&family=IBM+Plex+Sans+Condensed:wght@400;600;700&display=swap">
<style>{css}</style>
<div class="page">
<header class="top">
  <div class="eyebrow">Rover 4×4 · Rev 3 · RCB-1 Rev 3 + PDB-1 Rev 1 + BDB-1 Rev 1 · 2026-11-09</div>
  <h1>Electrical schematic</h1>
  <p class="lede">36 V e-bike pack, four ZS-X11H hub motor controllers, the battery board on the 42 V side, the carrier board with the ESP32-S3-ETH (firmware 2.5) and the power board for everything on 12 V. Pins and addresses match <code>config.h</code>. Off-sheet connections are the pointed labels: the same name on two sheets is the same wire.</p>
  <nav class="sheets">{nav}<a href="#tables"><span>+</span>Pin maps and parts</a></nav>
  <p class="hint">On a phone, scroll each sheet sideways.</p>
</header>
{secs}
<section id="tables" class="sh"><header><h2><span class="no">Tables</span>Pin maps, fuses and parts</h2></header>
<div class="grid2">
<div><h3>ESP32-S3 pins</h3>{table(['Pin','Net','Goes to'], esp)}</div>
<div><h3>MCP23017 pins</h3>{table(['Pin','Dir','Function'], mcp)}</div>
<div><h3>Fuses and wire</h3>{table(['Ref','Fuse','Wire','Circuit'], fuses)}</div>
<div><h3>Parts</h3>{table(['Ref','Part'], parts)}</div>
</div></section>
<footer>Rev 3: the electronics are three boards. The battery board (BDB-1) replaces the distribution block, the 42 V fuse terminal, the precharge relay and resistor and the sense-lead fuse. The carrier (RCB-1 Rev 3) replaces the buffer, expander, ADC and module wiring; the power board (PDB-1) replaces the buck, the MOSFET and high-side modules and the DIN fuse terminals. Check the contactor's coil and terminal markings when it arrives.</footer>
</div>'''
open('rover-schematic.html','w').write(html)
print(len(html))
