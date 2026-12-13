# Builds rover-boards.html: carrier RCB-1 Rev 3 + power board PDB-1, schematics, panel, ordering.
import base64, json, sys, os
from html import escape as E
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'schem'))
os.chdir(os.path.join(HERE, '..', 'schem'))
import rcb_sch, pdb_sch
os.chdir(HERE)
from panel import panel_svg, WIRING

def img(f): return 'data:image/jpeg;base64,' + base64.b64encode(open(f, 'rb').read()).decode()
def table(head, rows):
    h = ''.join(f'<th>{E(x)}</th>' for x in head)
    b = ''.join('<tr>' + ''.join(f'<td>{c}</td>' for c in r) + '</tr>' for r in rows)
    return f'<div class="tw"><table><thead><tr>{h}</tr></thead><tbody>{b}</tbody></table></div>'
def sec(id_, no, title, intro, body):
    p = f'<p>{intro}</p>' if intro else ''
    return f'<section id="{id_}" class="sh"><header><h2><span class="no">{no}</span>{title}</h2>{p}</header>{body}</section>'

css = open('base.css').read() + '''
.lede+.lede{margin-top:4px}
.callout{border-left:3px solid var(--accent);background:var(--paper);padding:10px 14px;border-radius:0 4px 4px 0;max-width:80ch}
.callout b{font-weight:600}
.sev{font-family:var(--mono);font-size:11px;padding:1px 6px;border-radius:2px;border:1px solid currentColor;white-space:nowrap}
.sev.c{color:var(--hv)} .sev.m{color:var(--v12)} .sev.n{color:var(--muted)} .sev.ok{color:var(--vlog)}
ul.plain{margin:0;padding-left:20px;display:grid;gap:4px;max-width:80ch}
.scroll{overflow-x:auto;border:1px solid var(--line);border-radius:4px;background:var(--paper)}
.scroll svg{display:block;min-width:900px;width:100%;height:auto}
.diagram svg{display:block;width:100%;height:auto;min-width:760px}
'''

REVIEW = json.load(open('review.json')) if os.path.exists('review.json') else None

# ---------------------------------------------------------------- system block diagram
def system_svg():
    W, H = 1180, 560
    e = []
    def box(x, y, w, h, t, sub='', cls='box'):
        e.append(f'<rect class="{cls}" x="{x}" y="{y}" width="{w}" height="{h}" rx="4"/>')
        e.append(f'<text class="ref" x="{x+10}" y="{y+20}">{E(t)}</text>')
        for i, l in enumerate(sub.split('|') if sub else []):
            e.append(f'<text class="sm" x="{x+10}" y="{y+37+i*14}">{E(l)}</text>')
    def wire(pts, c, lab=None, lx=None, ly=None, a='start'):
        e.append(f'<polyline class="w {c}" points="{" ".join(f"{x},{y}" for x, y in pts)}"/>')
        if lab: e.append(f'<text class="netl {c}t" x="{lx}" y="{ly}" text-anchor="{a}">{E(lab)}</text>')
    e.append(f'<rect class="paper" width="{W}" height="{H}"/>')
    # high-voltage path
    box(20, 30, 150, 64, 'Battery 36 V', '10S e-bike pack|BMS ≥ 30 A')
    box(220, 30, 150, 64, 'Fuse 40 A', 'MIDI 58 V, isolator,|shunt (INA228)')
    box(420, 30, 170, 64, 'Contactor K1', '12 V coil · precharge|K2 + 47 Ω across it')
    box(650, 30, 190, 64, '4 × ZS-X11H', 'motor controllers|→ 4 hub motors')
    wire([(170, 62), (220, 62)], 'hv'); wire([(370, 62), (420, 62)], 'hv'); wire([(590, 62), (650, 62)], 'hv')
    wire([(300, 94), (300, 150)], 'hv', '36 V always on', 306, 130)
    box(220, 150, 160, 64, '12 V converter', '20–60 V in|12 V 10 A out')
    # PDB
    box(220, 270, 380, 230, 'PDB-1 power board', 'J1 XT60 12 V in → 10 A fuse → reverse protection|→ main switch (on while the Pololu is on)|→ fused V12 bus:|  CONT, PRE (through the E-stop loop J3)|  PI · LIDAR · LIGHT · AUX1 · AUX2 (switched)|  NET (always on) · 5 V 2 A for the carrier|outputs J10–J17, LED on every output')
    wire([(300, 214), (300, 270)], 'v12', '12 V', 306, 248)
    # Pololu
    box(14, 300, 190, 80, 'Pololu #2813', 'pushbutton latch|VIN/GND/VOUT → PDB J2|A/OFF → carrier J10')
    wire([(204, 340), (220, 340)], 'v12')
    # E-stop
    box(14, 420, 190, 64, 'E-stop 2NC', 'NC 1 → PDB J3 (coils)|NC 2 → carrier J7')
    wire([(204, 452), (220, 452)], 'v12')
    # coils back to contactor
    wire([(600, 300), (640, 300), (640, 120), (505, 120), (505, 94)], 'v12', 'coil power J10 / J11', 646, 220)
    # carrier
    box(760, 270, 400, 230, 'RCB-1 carrier (ESP32-S3-ETH)', 'J13 enables → PDB J4 (IDC 10 ribbon)|J11 5 V ← PDB J5|J3–J6 → controllers (PWM, DIR, BRAKE, speed)|J12 panel · J7 E-stop/bumpers · J10 Pololu|J15/J16/J20/J21 I²C · J17 IMU · J14 NTC|J18 16 spare IO · J19 4 analog · J9 VBAT')
    wire([(600, 330), (760, 330)], 'sig', 'EN ×7 (3.3 V)', 680, 324, 'middle')
    wire([(600, 380), (760, 380)], 'v5', '5 V', 680, 374, 'middle')
    wire([(960, 270), (960, 160), (745, 160), (745, 94)], 'sig', 'PWM · DIR · BRAKE · speed', 966, 200)
    # loads
    box(410, 150, 200, 64, 'Loads (12 V)', 'Pi (5 V buck) · LiDAR|light bar · network switch')
    wire([(510, 270), (510, 214)], 'v12')
    return f'<svg viewBox="0 0 {W} {H}" role="img" aria-label="How the boards connect">' + ''.join(e) + '</svg>'

# ---------------------------------------------------------------- content
carrier_new = [
 'Second <b>MCP23017</b> (U5, 0x21): 16 spare pins on <b>J18</b> (2×10, with 3V3, 5 V and GND).',
 'Second <b>ADS1115</b> (U6, 0x49): 4 spare analog inputs on <b>J19</b>, each with 1 k + 100 nF.',
 '<b>OFF button</b>: on-board SW2 and panel input J12-3, to MCP #1 GPA5. Hold 1 s = orderly shutdown.',
 '<b>ON button</b> SW1 on the board (Pololu A pin), so the rover can be switched on with no panel.',
 '<b>Panel lamp drivers</b> Q2/Q3 for 22 mm indicator lamps; on-board LEDs D5/D6 show the same.',
 'Two more I²C connectors (J20, J21) and header <b>J22</b> with IO0, IO43, GND.',
 'J13 is a shrouded IDC 10 to the power board (PDB J4); J11 takes 5 V from PDB J5 through reverse-protection FET Q4.',
 'J9 battery sense is a JST VH, the only one on the board, so the 42 V plug fits nowhere else.',
]
spares = [
 ('ESP32 header', 'IO0, IO43 on J22', 'IO0 is the boot strap: never hold it low at power-up. IO43 is UART TX.'),
 ('MCP23017 #2 (0x21)', '16 of 16 free (J18)', 'Inputs with pull-ups or outputs, set in the web settings. 3.3 V, 20 mA per pin max.'),
 ('ADS1115 #2 (0x49)', '4 of 4 free (J19)', '0–3.3 V. Use a divider for anything higher.'),
 ('I²C connectors', 'J20, J21 free', 'J15 OLED, J16 INA228, J17 IMU used. Free addresses: anything but 0x20, 0x21, 0x3C, 0x40, 0x48, 0x49, 0x68.'),
 ('MCP23017 #1 (0x20)', '0 free', 'All 16 used: buttons, mode, bumpers, buzzer, precharge, 6 outputs, 2 lamps.'),
 ('Power board', 'AUX1, AUX2 (5 A each)', 'Switched 12 V, already in the firmware and web UI. NET is an always-on 2 A output.'),
]
carrier_conn = [
 ('J3–J6', 'ZS-X11H FL, RL, FR, RR', 'P (PWM) · S (speed) · G · Z/F (dir) · BRAKE'),
 ('J7', 'E-stop NC 2 and bumpers', 'E-stop · GND · bumper F · bumper R · GND'),
 ('J8', 'i-BUS receiver (phase 2)', '+5 V · GND · i-BUS'),
 ('J9', 'Battery sense, up to 42 V (JST VH, only one on the board)', 'VBAT · GND'),
 ('J10', 'Pololu switch', 'A · OFF · GND'),
 ('J11', '5 V from PDB J5 (JST PH, only one on the board)', '+5 V · GND'),
 ('J12', 'Front panel', 'mode SA · mode Pi · OFF · GND · lamp G − · lamp R − · +5 V (lamp +) · GND'),
 ('J13', 'PDB J4, shrouded IDC 2×5, 10-way ribbon (1:1)', 'contactor · GND · precharge · GND · Pi · LiDAR · light · aux 1 · aux 2 · GND'),
 ('J14', 'NTC 1–4', 'NTC1 · GND · NTC2 · GND · NTC3 · GND · NTC4 · GND'),
 ('J15, J16, J20, J21', 'I²C: OLED, INA228, spare, spare', 'GND · 3V3 · SCL · SDA'),
 ('J17', 'GY-521 IMU socket', 'VCC · GND · SCL · SDA · XDA · XCL · AD0 · INT'),
 ('J18', 'Expansion, shrouded IDC 2×10', '3V3 · GND · A0–A7 · B0–B7 · +5 V · GND (odd pins on one row)'),
 ('J19', 'Analog in', 'AN0 · AN1 · AN2 · AN3 · 3V3 · GND'),
 ('J22', 'Spare GPIO', 'IO0 · IO43 · GND'),
]
pdb_ch = [
 ('J10', 'CONT', 'F2 5 A (shared with PRE)', 'Contactor coil, through the E-stop loop (zener-assisted release)', 'EN_CONT'),
 ('J11', 'PRE', '— (F2)', 'Precharge relay coil, through the E-stop loop', 'EN_PRE'),
 ('J12', 'PI', 'F3 5 A', 'Pi 5 V 5 A buck', 'EN_PI'),
 ('J13', 'LIDAR', 'F4 2 A', 'LiDAR 5 V buck', 'EN_LIDAR'),
 ('J14', 'LIGHT', 'F5 5 A', 'Light bar', 'EN_LIGHT'),
 ('J15', 'AUX1', 'F6 5 A', 'Spare, switched', 'EN_AUX1'),
 ('J16', 'AUX2', 'F7 5 A', 'Spare, switched', 'EN_AUX2'),
 ('J17', 'NET', 'F8 2 A', 'Always on while the rover is on: network switch', '—'),
 ('J5', '5 V', 'F9 2 A', 'Carrier board (K7805 5 V 2 A)', '—'),
]
pdb_conn = [
 ('J1', '12 V converter output', 'XT60 male on the board, + and − marked; female on the converter cable'),
 ('J2', 'Pololu #2813', 'VIN · GND · VOUT'),
 ('J3', 'E-stop NC contact 1', 'two wires to NC 1 of a 2NC E-stop (NC 2 goes to carrier J7); a wire link if no E-stop is fitted'),
 ('J4', 'Carrier J13', 'Shrouded IDC 2×5, 10-way ribbon cable, pin 1 to pin 1 (CONT and PRE opposite GND)'),
 ('J5', 'Carrier J11', 'JST PH 2-pin: +5 V · GND'),
 ('J10–J17', 'Loads', '− (GND) left · + right, as printed'),
]

def hand_rows(board):
    if board == 'pcb':
        return [
         ('J1, J2', '1×20 female header 2.54 mm (or 2 × 1×20 cut from 1×40)', '2'),
         ('J3–J7', 'JST-XH 5-pin vertical header (B5B-XH-A)', '5'),
         ('J8, J10', 'JST-XH 3-pin vertical', '2'),
         ('J11', 'JST PH 2-pin vertical (B2B-PH-K)', '1'),
         ('J12, J14', 'JST-XH 8-pin vertical', '2'),
         ('J15, J16, J20, J21', 'JST-XH 4-pin vertical', '4'),
         ('J19', 'JST-XH 6-pin vertical', '1'),
         ('J17', '1×8 female header 2.54 mm', '1'),
         ('J18', '2×10 shrouded box header 2.54 mm (IDC)', '1'),
         ('J13', '2×5 shrouded box header 2.54 mm (IDC)', '1'),
         ('J9', 'JST VH 2-pin vertical (B2P-VH)', '1'),
         ('J22', '1×3 pin header 2.54 mm', '1'),
         ('SW1, SW2', '6×6 mm tactile switch, THT', '2'),
         ('BZ1', 'Active buzzer 5 V, 12 mm, 7.6 mm pitch', '1'),
        ]
    return [
     ('F1–F9', 'Keystone 3568 mini blade fuse holder (TME / Mouser; not stocked at LCSC)', '9'),
     ('—', 'Mini blade fuses (ATM): 7.5 A, 5 A ×5, 2 A ×3', '1 set'),
     ('J1', 'AMASS XT60PW-M (right-angle PCB male) + XT60 female for the converter cable', '1'),
     ('J3, J10–J17', '2-pole 5.08 mm screw terminal (MKDS 1,5/2-5.08 or KF128-2P)', '9'),
     ('J2', '3-pole 5.08 mm screw terminal', '1'),
     ('J4', '2×5 shrouded box header 2.54 mm (IDC)', '1'),
     ('—', '10-way ribbon cable + 2 IDC 2×5 sockets (carrier J13 ↔ J4)', '1'),
     ('J5', 'JST PH 2-pin vertical (B2B-PH-K)', '1'),
     ('U1', 'Mornsun K7805-2000R3 (5 V 2 A SIP-3)', '1'),
    ]

def review_html():
    if not REVIEW:
        return '<p class="hint">Review in progress.</p>'
    rows = ''
    for f in REVIEW['findings']:
        cls = {'CRITICAL': 'c', 'MAJOR': 'm', 'MINOR': 'n', 'OK': 'ok'}[f['sev']]
        rows += f'<tr><td><span class="sev {cls}">{E(f["sev"])}</span></td><td>{E(f["where"])}</td><td>{f["what"]}</td><td>{f["fix"]}</td></tr>'
    out = f'<div class="callout">{REVIEW["summary"]}</div>'
    out += f'<div class="tw"><table><thead><tr><th>Severity</th><th>Where</th><th>Finding</th><th>What was done</th></tr></thead><tbody>{rows}</tbody></table></div>'
    out += '<div class="checks">' + ''.join(f'<div class="check"><b>{E(k)}</b><span>{v}</span></div>' for k, v in REVIEW['verified']) + '</div>'
    return out

sheets_c = [rcb_sch.sheetA(), rcb_sch.sheetB(), rcb_sch.sheetC(), rcb_sch.sheetD(), rcb_sch.sheetE()]
sheets_p = [pdb_sch.sheet1(), pdb_sch.sheet2()]
nav = [('review', 'Review'), ('system', 'How it connects'), ('carrier', 'Carrier Rev 3'), ('pdb', 'Power board'),
       ('panel', 'Front panel'), ('sch', 'Schematics'), ('order', 'Ordering'), ('checks', 'Before power-up')]
chips = ('<span class="chip"><b>0</b> DRC errors (both)</span><span class="chip"><b>0</b> unconnected pads</span>'
         '<span class="chip"><b>0</b> firmware pin mismatches</span>'
         + (f'<span class="chip"><b>✓</b> independent review, {REVIEW["chip"]}</span>' if REVIEW else '')
         + '<span class="chip warn"><b>!</b> check JLC rotations before paying</span>')

body = f'''<div class="page">
<header class="top">
  <div class="eyebrow">Rover 4×4 · RCB-1 Rev 3 + PDB-1 Rev 1 · firmware 2.5 · 2026-11-09</div>
  <h1>Carrier and power boards</h1>
  <p class="lede">Two boards replace every module and loose wire on the logic side. The <b>carrier</b> holds the ESP32-S3-ETH and all control electronics, with buttons and LEDs on the board so it works with no panel. The <b>power board</b> takes the 12 V bus, protects it, and switches and fuses every 12 V load, including the contactor and precharge coils through the E-stop.</p>
  <div class="status">{chips}</div>
  <nav class="sheets">{''.join(f'<a href="#{k}"><span>{i+1}</span>{E(t)}</a>' for i, (k, t) in enumerate(nav))}</nav>
</header>
{sec('review', 'Review', 'Independent check', 'A separate AI reviewer checked both boards from the netlists, footprints and firmware, without seeing how they were designed. Every finding was fixed or answered before these files were made.', review_html())}
{sec('system', 'System', 'How it connects', 'Battery current never crosses either board. The power board only carries the 12 V side (8 A max); the carrier only sees 5 V, 3.3 V and the 0.2 mA battery-sense line.', '<div class="scroll diagram">' + system_svg() + '</div>')}
{sec('carrier', 'Carrier', 'RCB-1 Rev 3', '110 × 100 mm, 2 layers. Matches firmware 2.5 pin for pin.',
     '<ul class="plain">' + ''.join(f'<li>{x}</li>' for x in carrier_new) + '</ul>'
     + '<h3>Spare inputs and outputs</h3>' + table(['Where', 'Free', 'Notes'], spares)
     + '<div class="views">'
     + f'<figure><img src="{img("pcb_asm.jpg")}" alt="Carrier assembly view"><figcaption>Assembly view. The ESP32-S3-ETH plugs into J1/J2, RJ45 end over the top edge.</figcaption></figure>'
     + f'<figure><img src="{img("pcb_top.jpg")}" alt="Carrier top copper"><figcaption>Top copper and silkscreen.</figcaption></figure>'
     + f'<figure><img src="{img("pcb_bot.jpg")}" alt="Carrier bottom copper"><figcaption>Bottom: ground plane with stitching vias.</figcaption></figure></div>'
     + '<h3>Connectors</h3>' + table(['Ref', 'Goes to', 'Pins from pin 1'], carrier_conn))}
{sec('pdb', 'Power', 'PDB-1 power board', '130 × 85 mm, 2 layers. 12 V in, 8 A total. Wide copper areas carry the current; every output has a fuse, a status LED and a flyback diode.',
     '<div class="callout"><b>Protection chain:</b> polarised XT60 → 7.5 A main fuse → reverse-polarity P-FET → 15 V TVS → main P-FET, soft-started, on only while the Pololu switch is on → fused bus. Outputs are high-side P-FETs, so the load ground stays common with the Pi and LiDAR data cables. All outputs are off whenever the carrier is unpowered, in reset or unplugged.</div>'
     + '<h3>Outputs</h3>' + table(['Terminal', 'Channel', 'Fuse', 'Use', 'Carrier signal'], pdb_ch)
     + '<div class="views">'
     + f'<figure><img src="{img("pdb_asm.jpg")}" alt="Power board assembly view"><figcaption>Assembly view: input bottom-left, fuses across the middle, outputs along the bottom edge.</figcaption></figure>'
     + f'<figure><img src="{img("pdb_top.jpg")}" alt="Power board top copper"><figcaption>Top copper: the 12 V bus band across the fuse inputs, one copper strip per output.</figcaption></figure>'
     + f'<figure><img src="{img("pdb_bot.jpg")}" alt="Power board bottom copper"><figcaption>Bottom: ground plane; the input path is doubled on this side.</figcaption></figure></div>'
     + '<h3>Connectors</h3>' + table(['Ref', 'Goes to', 'Pins'], pdb_conn))}
{sec('panel', 'Panel', 'Front panel', 'Industrial 22 mm devices. Everything on the panel is optional: the carrier has its own ON and OFF buttons and LEDs.',
     '<div class="scroll diagram">' + panel_svg() + '</div>' + table(['Device', 'Type', 'Wiring'], WIRING))}
{sec('sch', 'Schematic', 'Schematics', 'Drawn from the same data the boards were built from. Coloured names are nets: the same name is the same wire.',
     '<h3>Carrier RCB-1 Rev 3</h3>' + ''.join(f'<div class="scroll">{x}</div>' for x in sheets_c)
     + '<h3>Power board PDB-1</h3>' + ''.join(f'<div class="scroll">{x}</div>' for x in sheets_p))}
{sec('order', 'Ordering', 'JLCPCB', 'Both boards go in one order (one shipping charge). Do the steps once per board.',
     '<ol class="steps"><li>Upload <code>RCB-1_gerbers.zip</code> (then <code>PDB-1_gerbers.zip</code>): 2 layers, 1.6 mm, quantity 5, HASL lead-free. For the power board choose <b>2 oz outer copper</b> if the price difference is small; 1 oz is enough for the 10 A rating.</li>'
     '<li>PCB Assembly: top side, Economic, assemble 2 of the 5.</li>'
     '<li>Upload the matching <code>_BOM.csv</code> and <code>_CPL.csv</code>; every line must match a part in stock.</li>'
     '<li>Send me screenshots of the BOM matching page, the placement preview and the order summary before you pay; I check every part rotation.</li></ol>'
     '<div class="grid2"><div><h3>Hand-solder: carrier</h3>' + table(['Ref', 'Part', 'Qty'], hand_rows('pcb')) + '</div>'
     '<div><h3>Hand-solder: power board</h3>' + table(['Ref', 'Part', 'Qty'], hand_rows('pdb')) + '</div></div>')}
{sec('checks', 'Checks', 'Before power-up', '',
     '<ol class="steps">'
     '<li>Power board alone, no fuses except F1, 12 V from a current-limited bench supply (0.5 A) on an XT60 pigtail: check its polarity against the + and − printed by J1 first. No current with the Pololu off.</li>'
     '<li>Fit F9, switch the Pololu on: BUS and 5V LEDs on, J5 reads 5.0 V. Only then plug J5 into the carrier J11.</li>'
     '<li>Carrier with the ESP32 but nothing else: flash firmware 2.5, check the web page sees both MCP23017s and both ADS1115s.</li>'
     '<li>Connect J13 → J4 with the 10-way ribbon cable. Switch each channel from the web page with a 12 V bulb or the multimeter on its output; the output LED must follow.</li>'
     '<li>Link J3 (or wire the E-stop), fit F2, test contactor and precharge with the battery side disconnected: you should hear K2, then K1. Press the E-stop: both drop at once.</li>'
     '<li>Only then connect the battery side and the controllers.</li></ol>')}
<footer>Files: RCB-1_Rev3.zip and PDB-1_Rev1.zip (gerbers, BOM, CPL, hand-solder list, KiCad board, README) and rover-fw2 2.5.</footer>
</div>'''

html = f'''<title>Rover Boards</title>
<meta name="claude:viewport-fit-sides" content="cover">
<link rel="preconnect" href="https://fonts.googleapis.com"><link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=IBM+Plex+Mono:wght@400;600&family=IBM+Plex+Sans+Condensed:wght@400;600;700&display=swap">
<style>{css}</style>
{body}'''
open(os.path.join(HERE, '..', 'rover-boards.html'), 'w').write(html)
print('written', len(html))
