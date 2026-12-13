"""Measuring-point drawings for the bench tests: carrier inputs, PDB-1, BDB-1.

Each board: KiCad front render (copper, mask, silk, outline), coloured
rings on the pads to touch, short pin labels, and callout boxes with leader
lines below / beside the board. Text stays short: the steps live in the
spreadsheet; the drawing only says where each point is.
"""
import math, re, subprocess, sys
from xml.sax.saxutils import escape as X
sys.path.insert(0, '/home/claude/work/b2')
from fp import fps

F = 'font-family="DejaVu Sans,Arial"'
FB = F + ' font-weight="bold"'
RED = '#e02424'; ORG = '#f08c00'; BLU = '#1d6fe0'; PUR = '#9b2fd6'; YEL = '#ffd54a'; WHT = '#ffffff'
GRN = '#22a046'; CYA = '#0aa5b5'; PNK = '#e0369b'; INK = '#111'; MUT = '#555'
SC = 13


def pads(path):
    D = {}
    for f in fps(path):
        th = math.radians(f['r'])
        for p in f['pads']:
            x = f['x'] + p['x'] * math.cos(th) + p['y'] * math.sin(th)
            y = f['y'] - p['x'] * math.sin(th) + p['y'] * math.cos(th)
            D.setdefault(f"{f['ref']}.{p['n']}", (x, y))
        D[f['ref']] = (f['x'], f['y'])
    return D


def board_svg(svgpath):
    svg = open(svgpath).read()
    for a, b in [('#C83434', '#2f7d45'), ('#D864FF', '#d9c27e'), ('#F2EDA1', '#ffffff'), ('#ECECEC', '#ffffff'), ('#D0D2CD', '#cfd3cc')]:
        svg = svg.replace(a, b).replace(a.lower(), b)
    return svg


class Sheet:
    def __init__(self, pcb, svg, bw, bh, extra_bottom, extra_right=0, extra_top=0, title='', foot=''):
        self.P = pads(pcb)
        self.svg = board_svg(svg)
        self.bw, self.bh = bw, bh
        self.x0, self.y0 = -4, -4 - extra_top
        self.W = bw + 8 + extra_right
        self.H = bh + 8 + extra_bottom + extra_top
        self.ov = []
        self.title, self.foot = title, foot

    def p(self, k):
        return self.P[k]

    def ring(self, k, col, r=1.2, w=0.5):
        x, y = self.p(k) if isinstance(k, str) else k
        self.ov.append(f'<circle cx="{x:.2f}" cy="{y:.2f}" r="{r}" fill="none" stroke="{col}" stroke-width="{w}"/>')

    def dot(self, k, col, r=1.4):
        x, y = self.p(k) if isinstance(k, str) else k
        self.ov.append(f'<circle cx="{x:.2f}" cy="{y:.2f}" r="{r}" fill="{col}" fill-opacity="0.35" stroke="{col}" stroke-width="0.5"/>')

    def lbl(self, x, y, t, col, anchor='start', size=1.6, outline=True, bold=True):
        st = 'stroke="#000" stroke-width="0.06"' if outline else ''
        self.ov.append(f'<text x="{x:.2f}" y="{y:.2f}" {FB if bold else F} font-size="{size}" fill="{col}" {st} text-anchor="{anchor}">{X(t)}</text>')

    def pinlbl(self, k, t, col, dx, dy, anchor='middle', size=1.5):
        x, y = self.p(k)
        self.lbl(x + dx, y + dy, t, col, anchor, size)

    def line(self, a, b, col, w=0.3):
        self.ov.append(f'<line x1="{a[0]:.2f}" y1="{a[1]:.2f}" x2="{b[0]:.2f}" y2="{b[1]:.2f}" stroke="{col}" stroke-width="{w}"/>')

    def poly(self, pts, col, w=0.3):
        d = ' '.join(f'{x:.2f},{y:.2f}' for x, y in pts)
        self.ov.append(f'<polyline points="{d}" fill="none" stroke="{col}" stroke-width="{w}"/>')

    def box(self, x, y, lines, col, w=None, size=1.75, head=None):
        """Callout box, top-left at (x, y). Returns (x, y, w, h)."""
        lh = size * 1.32
        if w is None:
            w = max(len(l) for l in lines + ([head] if head else [])) * size * 0.56 + 2.4
        h = lh * (len(lines) + (1 if head else 0)) + 1.6
        self.ov.append(f'<rect x="{x:.2f}" y="{y:.2f}" width="{w:.2f}" height="{h:.2f}" rx="0.8" fill="#fff" stroke="{col}" stroke-width="0.4"/>')
        yy = y + 0.6 + lh * 0.82
        if head:
            self.lbl(x + 1.2, yy, head, col if col != WHT else INK, 'start', size, False, True)
            yy += lh
        for l in lines:
            self.lbl(x + 1.2, yy, l, INK, 'start', size, False, False)
            yy += lh
        return x, y, w, h

    def render(self, out):
        svg = self.svg
        svg = re.sub(r'width="[^"]*" height="[^"]*" viewBox="[^"]*"',
                     f'width="{self.W*SC:.0f}" height="{self.H*SC:.0f}" viewBox="{self.x0} {self.y0} {self.W} {self.H}"', svg, count=1)
        bg = (f'<rect x="{self.x0}" y="{self.y0}" width="{self.W}" height="{self.H}" fill="#fff"/>'
              f'<rect x="0" y="0" width="{self.bw}" height="{self.bh}" rx="2" fill="#1f6b3a"/>')
        svg = svg.replace('<title>', bg + '<title>', 1)
        extra = ''.join(self.ov)
        if self.title:
            extra += f'<text x="0" y="{self.y0 + 3.2}" {FB} font-size="2.6" fill="{INK}">{X(self.title)}</text>'
        if self.foot:
            extra += f'<text x="{self.x0 + self.W - 2}" y="{self.y0 + self.H - 1.5}" {F} font-size="1.5" fill="{MUT}" text-anchor="end">{X(self.foot)}</text>'
        svg = svg.replace('</svg>', extra + '</svg>')
        open(out + '.svg', 'w').write(svg)
        subprocess.run(['rsvg-convert', out + '.svg', '-o', out + '.png'], check=True)
