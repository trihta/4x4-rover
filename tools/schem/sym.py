# Tiny SVG schematic helpers. All coordinates in drawing units (viewBox).
from html import escape as E

class S:
    def __init__(s, w, h):
        s.w, s.h, s.e = w, h, []
    def add(s, x): s.e.append(x); return s
    # ---- wires
    def L(s, *pts, c='sig'):
        return s.add(f'<polyline class="w {c}" points="{" ".join(f"{x},{y}" for x,y in pts)}"/>')
    def dot(s, x, y, c='sig'):
        return s.add(f'<circle class="j {c}" cx="{x}" cy="{y}" r="3.2"/>')
    # ---- text
    def T(s, x, y, t, c='t', a='start', rot=None):
        tr = f' transform="rotate({rot} {x} {y})"' if rot is not None else ''
        return s.add(f'<text class="{c}" x="{x}" y="{y}" text-anchor="{a}"{tr}>{E(t)}</text>')
    # ---- boxes (modules)
    def box(s, x, y, w, h, ref, name, lines=(), c='box', off=0):
        s.add(f'<rect class="{c}" x="{x}" y="{y}" width="{w}" height="{h}" rx="3"/>')
        s.T(x+8, y+17+off, ref, 'ref')
        s.T(x+8+len(ref)*7.8+6, y+17+off, name, 'nm')
        for i, l in enumerate(lines):
            s.T(x+8, y+33+off+i*14, l, 'sm')
        return s
    def pin(s, x, y, label, side):
        # side: where the pin sits on the box: l, r, t, b. Text goes inside.
        if side == 'l': s.T(x+6, y+4, label, 'pn')
        elif side == 'r': s.T(x-6, y+4, label, 'pn', 'end')
        elif side == 't': s.T(x, y+14, label, 'pn', 'middle')
        else: s.T(x, y-6, label, 'pn', 'middle')
        return s.add(f'<circle class="pd" cx="{x}" cy="{y}" r="2"/>')
    # ---- passive symbols (horizontal, centred; leads to cx±20 unless noted)
    def _g(s, inner, cx, cy, rot):
        return s.add(f'<g transform="rotate({rot} {cx} {cy})">{inner}</g>' if rot else inner)
    def res(s, cx, cy, ref='', val='', v=False, c='sig', lab=None):
        inner = (f'<line class="w {c}" x1="{cx-20}" y1="{cy}" x2="{cx-14}" y2="{cy}"/>'
                 f'<line class="w {c}" x1="{cx+14}" y1="{cy}" x2="{cx+20}" y2="{cy}"/>'
                 f'<rect class="sym" x="{cx-14}" y="{cy-5}" width="28" height="10"/>')
        s._g(inner, cx, cy, 90 if v else 0)
        s._lab(cx, cy, ref, val, v, lab)
        return s
    def fuse(s, cx, cy, ref='', val='', v=False, c='sig', lab=None):
        inner = (f'<line class="w {c}" x1="{cx-24}" y1="{cy}" x2="{cx-17}" y2="{cy}"/>'
                 f'<line class="w {c}" x1="{cx+17}" y1="{cy}" x2="{cx+24}" y2="{cy}"/>'
                 f'<rect class="sym" x="{cx-17}" y="{cy-6}" width="34" height="12"/>'
                 f'<line class="sym" x1="{cx-17}" y1="{cy}" x2="{cx+17}" y2="{cy}"/>')
        s._g(inner, cx, cy, 90 if v else 0)
        s._lab(cx, cy, ref, val, v, lab)
        return s
    def sw(s, cx, cy, ref='', val='', nc=False, v=False, c='sig', lab=None):
        if nc:
            inner = (f'<line class="w {c}" x1="{cx-20}" y1="{cy}" x2="{cx-12}" y2="{cy}"/>'
                     f'<line class="w {c}" x1="{cx+12}" y1="{cy}" x2="{cx+20}" y2="{cy}"/>'
                     f'<line class="sym" x1="{cx+12}" y1="{cy}" x2="{cx+12}" y2="{cy-9}"/>'
                     f'<line class="sym" x1="{cx-12}" y1="{cy}" x2="{cx+16}" y2="{cy-6}"/>'
                     f'<circle class="pd" cx="{cx-12}" cy="{cy}" r="2"/>')
        else:
            inner = (f'<line class="w {c}" x1="{cx-20}" y1="{cy}" x2="{cx-12}" y2="{cy}"/>'
                     f'<line class="w {c}" x1="{cx+12}" y1="{cy}" x2="{cx+20}" y2="{cy}"/>'
                     f'<line class="sym" x1="{cx-12}" y1="{cy}" x2="{cx+11}" y2="{cy-10}"/>'
                     f'<circle class="pd" cx="{cx-12}" cy="{cy}" r="2"/><circle class="pd" cx="{cx+12}" cy="{cy}" r="2"/>')
        s._g(inner, cx, cy, 90 if v else 0)
        s._lab(cx, cy, ref, val, v, lab)
        return s
    def diode(s, cx, cy, ref='', val='', rot=0, c='sig', lab=None, led=False):
        # rot 0: anode left, cathode right (conducts left -> right)
        inner = (f'<line class="w {c}" x1="{cx-20}" y1="{cy}" x2="{cx-7}" y2="{cy}"/>'
                 f'<line class="w {c}" x1="{cx+7}" y1="{cy}" x2="{cx+20}" y2="{cy}"/>'
                 f'<polygon class="sym" points="{cx-7},{cy-7} {cx-7},{cy+7} {cx+7},{cy}"/>'
                 f'<line class="sym" x1="{cx+7}" y1="{cy-7}" x2="{cx+7}" y2="{cy+7}"/>')
        if led:
            inner += (f'<line class="sym thin" x1="{cx-1}" y1="{cy-9}" x2="{cx+5}" y2="{cy-16}"/>'
                      f'<line class="sym thin" x1="{cx+5}" y1="{cy-9}" x2="{cx+11}" y2="{cy-16}"/>')
        s._g(inner, cx, cy, rot)
        s._lab(cx, cy, ref, val, rot in (90, 270), lab)
        return s
    def cap(s, cx, cy, ref='', val='', v=True, c='sig', lab=None):
        inner = (f'<line class="w {c}" x1="{cx-16}" y1="{cy}" x2="{cx-3}" y2="{cy}"/>'
                 f'<line class="w {c}" x1="{cx+3}" y1="{cy}" x2="{cx+16}" y2="{cy}"/>'
                 f'<line class="sym" x1="{cx-3}" y1="{cy-8}" x2="{cx-3}" y2="{cy+8}"/>'
                 f'<line class="sym" x1="{cx+3}" y1="{cy-8}" x2="{cx+3}" y2="{cy+8}"/>')
        s._g(inner, cx, cy, 90 if v else 0)
        s._lab(cx, cy, ref, val, v, lab)
        return s
    def coil(s, cx, cy, ref='', val='', v=True, c='sig', lab=None):
        inner = (f'<line class="w {c}" x1="{cx-22}" y1="{cy}" x2="{cx-15}" y2="{cy}"/>'
                 f'<line class="w {c}" x1="{cx+15}" y1="{cy}" x2="{cx+22}" y2="{cy}"/>'
                 f'<rect class="sym" x="{cx-15}" y="{cy-8}" width="30" height="16"/>'
                 f'<line class="sym thin" x1="{cx-15}" y1="{cy+8}" x2="{cx+15}" y2="{cy-8}"/>')
        s._g(inner, cx, cy, 90 if v else 0)
        s._lab(cx, cy, ref, val, v, lab)
        return s
    def ntc(s, cx, cy, ref='', val='', v=True, c='sig', lab=None):
        inner = (f'<line class="w {c}" x1="{cx-20}" y1="{cy}" x2="{cx-14}" y2="{cy}"/>'
                 f'<line class="w {c}" x1="{cx+14}" y1="{cy}" x2="{cx+20}" y2="{cy}"/>'
                 f'<rect class="sym" x="{cx-14}" y="{cy-5}" width="28" height="10"/>'
                 f'<polyline class="sym thin" points="{cx-12},{cy+9} {cx-6},{cy+9} {cx+10},{cy-9}"/>')
        s._g(inner, cx, cy, 90 if v else 0)
        s._lab(cx, cy, ref, val, v, lab)
        return s
    def pfet(s, cx, cy, ref='', val='', c='v12'):
        """P-MOSFET, source on top. Terminals: G (cx-30, cy), S (cx+12, cy-30), D (cx+12, cy+30)."""
        s.add(f'<line class="w sig" x1="{cx-30}" y1="{cy}" x2="{cx-10}" y2="{cy}"/>'
              f'<line class="sym" x1="{cx-10}" y1="{cy-13}" x2="{cx-10}" y2="{cy+13}"/>'
              + ''.join(f'<line class="sym" x1="{cx-4}" y1="{cy+o-6}" x2="{cx-4}" y2="{cy+o+6}"/>' for o in (-12, 0, 12)) +
              f'<polyline class="w {c}" points="{cx-4},{cy-12} {cx+12},{cy-12} {cx+12},{cy-30}"/>'
              f'<polyline class="w {c}" points="{cx-4},{cy+12} {cx+12},{cy+12} {cx+12},{cy+30}"/>'
              f'<polyline class="w {c}" points="{cx-4},{cy} {cx+12},{cy} {cx+12},{cy-12}"/>'
              f'<polygon class="sym" style="fill:var(--ink)" points="{cx+8},{cy} {cx+1},{cy-4} {cx+1},{cy+4}"/>')
        s.T(cx+18, cy-14, 'S', 'tiny'); s.T(cx+18, cy+24, 'D', 'tiny'); s.T(cx-28, cy-5, 'G', 'tiny')
        if ref: s.T(cx+20, cy+2, ref, 'ref sm')
        if val: s.T(cx+20, cy+14, val, 'sm')
        return s
    def npn(s, cx, cy, ref='', val=''):
        """NPN. Terminals: B (cx-30, cy), C (cx+12, cy-30), E (cx+12, cy+30)."""
        s.add(f'<line class="w sig" x1="{cx-30}" y1="{cy}" x2="{cx-8}" y2="{cy}"/>'
              f'<line class="sym" x1="{cx-8}" y1="{cy-13}" x2="{cx-8}" y2="{cy+13}"/>'
              f'<polyline class="w sig" points="{cx-8},{cy-5} {cx+12},{cy-17} {cx+12},{cy-30}"/>'
              f'<polyline class="w gnd" points="{cx-8},{cy+5} {cx+12},{cy+17} {cx+12},{cy+30}"/>'
              f'<polygon class="sym" style="fill:var(--ink)" points="{cx+12},{cy+17} {cx+3},{cy+16} {cx+7},{cy+9}"/>')
        if ref: s.T(cx+18, cy-2, ref, 'ref sm')
        if val: s.T(cx+18, cy+10, val, 'sm')
        return s
    def _lab(s, cx, cy, ref, val, v, lab):
        if lab == 'none': return
        if v:
            pos = lab or 'r'
            if pos == 'r':
                if ref: s.T(cx+12, cy-2, ref, 'ref sm')
                if val: s.T(cx+12, cy+11, val, 'sm')
            else:
                if ref: s.T(cx-12, cy-2, ref, 'ref sm', 'end')
                if val: s.T(cx-12, cy+11, val, 'sm', 'end')
        else:
            pos = lab or 'tb'
            if pos == 'tb':
                if ref: s.T(cx, cy-12, ref, 'ref sm', 'middle')
                if val: s.T(cx, cy+21, val, 'sm', 'middle')
            elif pos == 't':
                if ref and val: s.T(cx, cy-12, f'{ref}  {val}', 'sm', 'middle')
                elif ref: s.T(cx, cy-12, ref, 'ref sm', 'middle')
            else:
                if ref: s.T(cx, cy+21, f'{ref}  {val}', 'sm', 'middle')
    def gnd(s, x, y, c='gnd'):
        return s.add(f'<line class="w {c}" x1="{x}" y1="{y}" x2="{x}" y2="{y+8}"/>'
                     f'<line class="sym gsym" x1="{x-9}" y1="{y+8}" x2="{x+9}" y2="{y+8}"/>'
                     f'<line class="sym gsym" x1="{x-6}" y1="{y+12}" x2="{x+6}" y2="{y+12}"/>'
                     f'<line class="sym gsym" x1="{x-3}" y1="{y+16}" x2="{x+3}" y2="{y+16}"/>')
    def rail(s, x, y, text, c='v33'):
        # small supply arrow pointing up with name
        s.add(f'<line class="w {c}" x1="{x}" y1="{y}" x2="{x}" y2="{y-8}"/>'
              f'<line class="w {c}" x1="{x-7}" y1="{y-8}" x2="{x+7}" y2="{y-8}"/>')
        return s.T(x, y-13, text, f'sm railt {c}t', 'middle')
    def flag(s, x, y, text, d='r', c='sig'):
        w = len(text)*6.9 + 18
        if d == 'r':
            pts = f'{x},{y} {x+8},{y-9} {x+w},{y-9} {x+w},{y+9} {x+8},{y+9}'; tx, a = x+12, 'start'
        else:
            pts = f'{x},{y} {x-8},{y-9} {x-w},{y-9} {x-w},{y+9} {x-8},{y+9}'; tx, a = x-12, 'end'
        s.add(f'<polygon class="flag {c}f" points="{pts}"/>')
        return s.T(tx, y+4, text, f'fl {c}t', a)
    def net(s, x, y, text, a='start', c='sig'):
        return s.T(x, y-5, text, f'netl {c}t', a)
    def note(s, x, y, lines, c='sm'):
        for i, l in enumerate(lines): s.T(x, y+i*15, l, c)
        return s
    def tblock(s, sheet, of, title, rev='Rev 2', date='2026-11-08'):
        x, y, w, h = s.w-370, s.h-78, 350, 62
        s.add(f'<rect class="tb" x="{x}" y="{y}" width="{w}" height="{h}"/>'
              f'<line class="tbl" x1="{x}" y1="{y+30}" x2="{x+w}" y2="{y+30}"/>'
              f'<line class="tbl" x1="{x+230}" y1="{y}" x2="{x+230}" y2="{y+h}"/>')
        s.T(x+10, y+20, 'ROVER 4×4 · ELECTRICAL', 'tbh')
        s.T(x+10, y+50, title, 'tbt')
        s.T(x+240, y+20, f'{rev}', 'tbt')
        s.T(x+240, y+50, f'Sheet {sheet}/{of}', 'tbt')
        s.T(x+w-6, y+h+14, date, 'sm', 'end')
        return s
    def svg(s, label):
        body = "\n".join(s.e)
        return (f'<svg class="sheet" viewBox="0 0 {s.w} {s.h}" role="img" aria-label="{E(label)}" '
                f'xmlns="http://www.w3.org/2000/svg"><defs><pattern id="grid-{abs(hash(label))%100000}" width="20" height="20" patternUnits="userSpaceOnUse"><path class="gridl" d="M20 0H0V20"/></pattern></defs>'
                f'<rect class="paper" width="{s.w}" height="{s.h}"/><rect width="{s.w}" height="{s.h}" fill="url(#grid-{abs(hash(label))%100000})"/>'
                f'<rect class="frame" x="8" y="8" width="{s.w-16}" height="{s.h-16}"/>{body}</svg>')
