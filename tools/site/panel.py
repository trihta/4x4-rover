# Front panel drilling drawing (mm), drawn as SVG at 4 px/mm.
K = 4.0
PW, PH = 200.0, 80.0
OX, OY = 60.0, 70.0          # drawing offset (px) for dimensions
HOLES = [  # (x, y, d, label, sub, wire)
    (32, 40, 22.3, 'E-STOP', '2NC, mushroom 40 mm', 'NC 1 → PDB J3 loop · NC 2 → carrier J7-1/2'),
    (122, 22, 22.3, 'GREEN LAMP', 'LED indicator', '− → J12-5 · + → J12-7 (5 V). 5–6 V lamp'),
    (122, 58, 22.3, 'RED LAMP', 'LED indicator', '− → J12-6 · + → J12-7 (5 V). 5–6 V lamp'),
    (152, 22, 22.3, 'ON', 'flush, green, 1 NO', 'NO → Pololu A and GND (in parallel with SW1)'),
    (152, 58, 22.3, 'OFF', 'flush, red, 1 NO', 'NO → J12-3 (OFF) + J12-4 GND'),
    (182, 40, 22.3, 'MODE', 'selector 3-pos, 2 NO', 'NO left → J12-1 · NO right → J12-2 · common → J12-4'),
]
OLED = (80, 40, 27.0, 16.0)   # window centre x, y, w, h
MOUNT = [(6, 6), (PW - 6, 6), (6, PH - 6), (PW - 6, PH - 6)]

def X(x): return OX + x * K
def Y(y): return OY + y * K

def panel_svg():
    w, h = int(OX + PW * K + 40), int(OY + PH * K + 150)
    e = []
    a = e.append
    a(f'<rect class="paper" width="{w}" height="{h}"/>')
    a(f'<rect x="{X(0)}" y="{Y(0)}" width="{PW*K}" height="{PH*K}" rx="{3*K}" class="box"/>')
    # dimension lines: overall
    a(f'<line class="sym thin" x1="{X(0)}" y1="{Y(0)-34}" x2="{X(PW)}" y2="{Y(0)-34}"/>')
    a(f'<text class="t" x="{X(PW/2)}" y="{Y(0)-40}" text-anchor="middle">{PW:.0f}</text>')
    a(f'<line class="sym thin" x1="{X(0)-34}" y1="{Y(0)}" x2="{X(0)-34}" y2="{Y(PH)}"/>')
    a(f'<text class="t" x="{X(0)-40}" y="{Y(PH/2)}" text-anchor="middle" transform="rotate(-90 {X(0)-40} {Y(PH/2)})">{PH:.0f}</text>')
    # x positions along the top, y positions on the left
    xs = sorted({x for x, *_ in HOLES} | {OLED[0]})
    for x in xs:
        a(f'<line class="sym thin" x1="{X(x)}" y1="{Y(0)-16}" x2="{X(x)}" y2="{Y(0)+4}" style="stroke-dasharray:2 2"/>')
        a(f'<text class="tiny" x="{X(x)}" y="{Y(0)-20}" text-anchor="middle">{x:g}</text>')
    for y in sorted({y for _, y, *_ in HOLES}):
        a(f'<line class="sym thin" x1="{X(0)-16}" y1="{Y(y)}" x2="{X(0)+4}" y2="{Y(y)}" style="stroke-dasharray:2 2"/>')
        a(f'<text class="tiny" x="{X(0)-20}" y="{Y(y)+3}" text-anchor="end">{y:g}</text>')
    # holes
    for (x, y, d, lab, sub, wire) in HOLES:
        r = d / 2 * K
        a(f'<circle cx="{X(x)}" cy="{Y(y)}" r="{r}" class="sym"/>')
        a(f'<line class="sym thin" x1="{X(x)-r-4}" y1="{Y(y)}" x2="{X(x)+r+4}" y2="{Y(y)}"/>'
          f'<line class="sym thin" x1="{X(x)}" y1="{Y(y)-r-4}" x2="{X(x)}" y2="{Y(y)+r+4}"/>')
        a(f'<text class="ref sm" x="{X(x)}" y="{Y(y)-r-6}" text-anchor="middle">{lab}</text>')
        if lab == 'E-STOP':
            a(f'<circle cx="{X(x)}" cy="{Y(y)}" r="{20*K}" class="sym thin" style="fill:none;stroke-dasharray:4 3"/>')
    # OLED window
    cx, cy, ww, hh = OLED
    a(f'<rect x="{X(cx-ww/2)}" y="{Y(cy-hh/2)}" width="{ww*K}" height="{hh*K}" class="sym"/>')
    a(f'<text class="ref sm" x="{X(cx)}" y="{Y(cy-hh/2)-6}" text-anchor="middle">OLED 0.96"</text>')
    a(f'<text class="tiny" x="{X(cx)}" y="{Y(cy)+3}" text-anchor="middle">window {ww:g} × {hh:g}</text>')
    for (x, y) in MOUNT:
        a(f'<circle cx="{X(x)}" cy="{Y(y)}" r="{2.2*K}" class="sym"/>')
    a(f'<text class="tiny" x="{X(6)}" y="{Y(PH)+16}" text-anchor="middle">4 × Ø4.5</text>')
    # legend
    ly = Y(PH) + 40
    a(f'<text class="tbh" x="{X(0)}" y="{ly}">ALL ROUND HOLES Ø22.3 mm (22 mm devices) · CENTRES IN mm FROM TOP-LEFT · 2-3 mm ALUMINIUM OR STEEL</text>')
    a(f'<text class="tiny" x="{X(0)}" y="{ly+18}">E-stop: dashed circle = 40 mm mushroom. OLED: check your module; fix it behind the window with M2 screws or tape.</text>')
    a(f'<text class="tiny" x="{X(0)}" y="{ly+34}">22 mm devices need 30 mm centre spacing and 45-60 mm depth behind the panel.</text>')
    a(f'<text class="tiny" x="{X(0)}" y="{ly+50}">Add a 3.2 mm anti-rotation notch if your devices have the tab.</text>')
    return (f'<svg class="sheet" viewBox="0 0 {w} {h}" role="img" aria-label="Front panel drilling drawing" '
            f'xmlns="http://www.w3.org/2000/svg">' + ''.join(e) + '</svg>')

WIRING = [(lab, sub, wire) for (_, _, _, lab, sub, wire) in HOLES]
