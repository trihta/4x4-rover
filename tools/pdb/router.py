# Grid A* router for a small 2-layer board. Exact-distance clearance checks
# against pads, tracks and vias; 45-degree moves with turn and via costs.
import json, math, heapq, sys, random
import numpy as np
sys.path.insert(0, '.')
from design import W, H, NET_W, ZONES, VIAS

G = 0.25                      # grid pitch, mm
CLR = 0.2                     # copper clearance
MARGIN = 0.02                 # extra safety on clearance
EDGE = 0.55                    # copper to board edge
VIA_R, VIA_DRILL = 0.3, 0.3   # via 0.6 / 0.3
SIG_W = 0.25
NX, NY = int(round(W / G)) + 1, int(round(H / G)) + 1
XS = np.arange(NX) * G; YS = np.arange(NY) * G
LAYER_COST = [1.0, 4.0]       # prefer top so the bottom stays mostly ground plane
VIA_COST = 10.0
TURN = {0: 0.0, 1: 0.35, 2: 1.0, 3: 3.0, 4: 50.0}
DIRS = [(1,0),(1,1),(0,1),(-1,1),(-1,0),(-1,-1),(0,-1),(1,-1)]

pads = json.load(open('pads.json'))
nets = sorted({p['net'] for p in pads if p['net']})
NID = {n: i for i, n in enumerate(nets)}

class Field:
    """Per-net distance fields: distance from each cell centre to that net's copper."""
    def __init__(s):
        s.d = {}          # (net, layer) -> float32 array (NY, NX)
        s.obj = {}        # net -> list of objects for undo
    def arr(s, net, l):
        k = (net, l)
        if k not in s.d: s.d[k] = np.full((NY, NX), 99.0, np.float32)
        return s.d[k]
    def stamp(s, net, l, kind, geom, reach=1.2):
        if kind == 'rect':
            x0, y0, x1, y1 = geom
        elif kind == 'seg':
            ax, ay, bx, by, hw = geom
            x0, x1 = min(ax, bx) - hw, max(ax, bx) + hw; y0, y1 = min(ay, by) - hw, max(ay, by) + hw
        else:
            cx, cy, r = geom; x0, y0, x1, y1 = cx - r, cy - r, cx + r, cy + r
        i0 = max(0, int((x0 - reach) / G)); i1 = min(NX, int((x1 + reach) / G) + 2)
        j0 = max(0, int((y0 - reach) / G)); j1 = min(NY, int((y1 + reach) / G) + 2)
        X, Y = np.meshgrid(XS[i0:i1], YS[j0:j1])
        if kind == 'rect':
            dx = np.maximum(np.maximum(x0 - X, X - x1), 0); dy = np.maximum(np.maximum(y0 - Y, Y - y1), 0)
            d = np.hypot(dx, dy)
        elif kind == 'seg':
            vx, vy = bx - ax, by - ay; L2 = vx * vx + vy * vy
            t = np.clip(((X - ax) * vx + (Y - ay) * vy) / L2, 0, 1) if L2 > 0 else 0
            d = np.maximum(np.hypot(X - (ax + t * vx), Y - (ay + t * vy)) - hw, 0)
        else:
            d = np.maximum(np.hypot(X - cx, Y - cy) - r, 0)
        a = s.arr(net, l); a[j0:j1, i0:i1] = np.minimum(a[j0:j1, i0:i1], d)
    def foreign(s, net, l):
        arrs = [a for (n, ll), a in s.d.items() if ll == l and n != net]
        return np.minimum.reduce(arrs) if arrs else np.full((NY, NX), 99.0, np.float32)

def edge_dist():
    X, Y = np.meshgrid(XS, YS)
    return np.minimum.reduce([X, W - X, Y, H - Y]).astype(np.float32)
EDGED = edge_dist()

def pad_layers(p):
    return [0] if p['smd'] else [0, 1]

HOLES = np.full((NY, NX), 99.0, np.float32)
def stamp_hole(x, y, r):
    i0, i1 = max(0, int((x - 2) / G)), min(NX, int((x + 2) / G) + 2)
    j0, j1 = max(0, int((y - 2) / G)), min(NY, int((y + 2) / G) + 2)
    X, Y = np.meshgrid(XS[i0:i1], YS[j0:j1])
    HOLES[j0:j1, i0:i1] = np.minimum(HOLES[j0:j1, i0:i1], np.maximum(np.hypot(X - x, Y - y) - r, 0))

def build_static(field):
    HOLES[:] = 99.0
    for p in pads:
        if p['drill'] > 0: stamp_hole(p['x'], p['y'], p['drill'] / 2)
    for p in pads:
        net = p['net'] if p['net'] else f"~{p['ref']}.{p['num']}"
        if p['npth']:
            for l in (0, 1): field.stamp('~hole', l, 'circ', (p['x'], p['y'], p['drill'] / 2 + (2.0 if p['drill'] >= 3 else 0.2)))   # screw head keep-out
            continue
        for l in pad_layers(p):
            field.stamp(net, l, 'rect', (p['bx0'], p['by0'], p['bx1'], p['by1']))
    for (zn, zl, r) in ZONES:
        for l in zl: field.stamp(zn, l, 'rect', r)
    for (vn, x, y) in VIAS:
        for l in (0, 1): field.stamp(vn, l, 'circ', (x, y, VIA_R))
        stamp_hole(x, y, VIA_DRILL / 2)

def in_zone(p):
    """True if a zone of the pad's own net covers a good part of the pad on one of its layers."""
    a = (p['bx1'] - p['bx0']) * (p['by1'] - p['by0'])
    for (zn, zl, (x0, y0, x1, y1)) in ZONES:
        if zn != p['net'] or not (set(zl) & set(pad_layers(p))): continue
        ov = max(0, min(x1, p['bx1']) - max(x0, p['bx0'])) * max(0, min(y1, p['by1']) - max(y0, p['by0']))
        if ov >= 0.3 * a: return True
    return False

def zone_cells(net, free):
    out = set()
    for (zn, zl, (x0, y0, x1, y1)) in ZONES:
        if zn != net: continue
        for l in zl:
            for i in range(int(math.ceil(x0 / G)), int(math.floor(x1 / G)) + 1):
                for j in range(int(math.ceil(y0 / G)), int(math.floor(y1 / G)) + 1):
                    if 0 <= i < NX and 0 <= j < NY and free[l][j, i]: out.add((i, j, l))
    return out

def inside_pad(p, x, y, shrink=0.08):
    """True if (x, y) lies inside the pad copper (shapes rotated by multiples of 90 degrees)."""
    w, h = p['sx'], p['sy']
    if int(round(p['rot'])) % 180 == 90: w, h = h, w
    dx, dy = abs(x - p['x']), abs(y - p['y'])
    if p['shape'] == 0:                       # circle
        return math.hypot(dx, dy) <= w / 2 - shrink
    if p['shape'] == 2:                       # oval (stadium)
        r = min(w, h) / 2
        ax, ay = max(dx - (w / 2 - r), 0), max(dy - (h / 2 - r), 0)
        return math.hypot(ax, ay) <= r - shrink
    return dx <= w / 2 - shrink and dy <= h / 2 - shrink

def pad_cells(p, l):
    i0, i1 = int(math.ceil(p['bx0'] / G)), int(math.floor(p['bx1'] / G))
    j0, j1 = int(math.ceil(p['by0'] / G)), int(math.floor(p['by1'] / G))
    cells = [(i, j, l) for i in range(i0, i1 + 1) for j in range(j0, j1 + 1) if inside_pad(p, i * G, j * G)]
    if not cells:
        cells = [(int(round(p['x'] / G)), int(round(p['y'] / G)), l)]
    return cells

def route_net(field, net, hw, own_ok):
    """Route all pads of one net. Returns (segments, vias) or None."""
    ps = [p for p in pads if p['net'] == net]
    zoned = any(z[0] == net for z in ZONES)
    if len(ps) < 2 and not zoned: return [], []
    need = hw + CLR + MARGIN
    free = []
    padf, trkf = field
    for l in (0, 1):
        fp = padf.foreign(net, l); ft = trkf.foreign(net, l)
        free.append(((fp >= need) | own_ok[l]) & (ft >= need) & (EDGED >= hw + EDGE))
    fv0 = np.minimum(padf.foreign(net, 0), trkf.foreign(net, 0)); fv1 = np.minimum(padf.foreign(net, 1), trkf.foreign(net, 1))
    via_ok = (fv0 >= VIA_R + CLR + MARGIN) & (fv1 >= VIA_R + CLR + MARGIN) & (EDGED >= VIA_R + EDGE) & (HOLES >= VIA_DRILL / 2 + 0.3)
    # tree starts with the pad nearest the centroid
    cx = sum(p['x'] for p in ps) / len(ps); cy = sum(p['y'] for p in ps) / len(ps)
    ps.sort(key=lambda p: (p['x'] - cx) ** 2 + (p['y'] - cy) ** 2)
    tree = set()
    if zoned:
        tree = zone_cells(net, free)
        todo = [p for p in ps if not in_zone(p)]
        for p in ps:
            if in_zone(p):
                for l in pad_layers(p): tree.update(pad_cells(p, l))
    else:
        for l in pad_layers(ps[0]): tree.update(pad_cells(ps[0], l))
        todo = ps[1:]
    segs, vias = [], []
    while todo:
        # nearest remaining pad to the tree
        tx = np.array([c[0] for c in tree]) * G; ty = np.array([c[1] for c in tree]) * G
        todo.sort(key=lambda p: np.min((tx - p['x']) ** 2 + (ty - p['y']) ** 2))
        tgt = todo.pop(0)
        goal = set()
        for l in pad_layers(tgt): goal.update(pad_cells(tgt, l))
        path = astar(tree, goal, (tgt['x'], tgt['y']), free, via_ok)
        if path is None: return None
        # convert path to segments and vias
        for a, b in zip(path, path[1:]):
            if a[2] != b[2]: vias.append((a[0] * G, a[1] * G))
            else: segs.append((a[0] * G, a[1] * G, b[0] * G, b[1] * G, a[2]))
        tree.update(path)
        for l in pad_layers(tgt): tree.update(pad_cells(tgt, l))
    return merge(segs), vias

import ctypes
_lib = ctypes.CDLL('./libastar.so')
_lib.astar.restype = ctypes.c_int
F32 = ctypes.POINTER(ctypes.c_float); I32 = ctypes.POINTER(ctypes.c_int); U8 = ctypes.POINTER(ctypes.c_uint8)
_turn = (ctypes.c_float * 5)(*[TURN[k] for k in range(5)])
_lcost = (ctypes.c_float * 2)(*LAYER_COST)
WIN = [0, 0, NX - 1, NY - 1]
def astar(starts, goals, gpos, free, via_ok):
    fr = np.ascontiguousarray(np.stack([free[0], free[1]]).astype(np.uint8))
    gm = np.zeros((2, NY, NX), np.uint8)
    for (i, j, l) in goals:
        if 0 <= i < NX and 0 <= j < NY: gm[l, j, i] = 1
    vo = np.ascontiguousarray(via_ok.astype(np.uint8))
    st = np.array([c for c in starts], np.int32).ravel()
    out = np.zeros(3 * 20000, np.int32)
    n = _lib.astar(NX, NY, fr.ctypes.data_as(U8), vo.ctypes.data_as(U8), gm.ctypes.data_as(U8),
                   st.ctypes.data_as(I32), len(starts), ctypes.c_float(gpos[0] / G), ctypes.c_float(gpos[1] / G),
                   _lcost, ctypes.c_float(VIA_COST), _turn, 3000000, out.ctypes.data_as(I32), 20000,
                   WIN[0], WIN[1], WIN[2], WIN[3])
    if n < 0: return None
    p = out[:3 * n].reshape(n, 3)[::-1]
    return [tuple(int(v) for v in r) for r in p]

def merge(segs):
    out = []
    for s in segs:
        if out:
            p = out[-1]
            if p[4] == s[4] and abs(p[2] - s[0]) < 1e-6 and abs(p[3] - s[1]) < 1e-6:
                d1 = (p[2] - p[0], p[3] - p[1]); d2 = (s[2] - s[0], s[3] - s[1])
                if abs(d1[0] * d2[1] - d1[1] * d2[0]) < 1e-9 and d1[0] * d2[0] + d1[1] * d2[1] > 0:
                    out[-1] = (p[0], p[1], s[2], s[3], s[4]); continue
        out.append(s)
    return out

FPC = {}
for _p in pads: FPC.setdefault(_p['ref'], []).append((_p['x'], _p['y']))
FPC = {k: (sum(a for a, _ in v) / len(v), sum(b for _, b in v) / len(v)) for k, v in FPC.items()}

def escape_cells(p):
    """Cells on the pad's long axis running outward past its end: lets narrow
    tracks leave fine-pitch pads (a track no wider than the pad keeps the same
    gap to its neighbours as the pad itself)."""
    if not p['smd']: return []
    w, h = p['sx'], p['sy']
    if int(round(p['rot'])) % 180 == 90: w, h = h, w
    cx, cy = FPC[p['ref']]
    out = []
    if w > h:   # axis along x
        sgn = 1 if p['x'] >= cx else -1
        j = int(round(p['y'] / G))
        if abs(j * G - p['y']) > 0.02: return []
        x = p['x']
        while abs(x - p['x']) <= w / 2 + 0.8:
            out.append((int(round(x / G)), j)); x += sgn * G
    else:
        sgn = 1 if p['y'] >= cy else -1
        i = int(round(p['x'] / G))
        if abs(i * G - p['x']) > 0.02: return []
        y = p['y']
        while abs(y - p['y']) <= h / 2 + 0.8:
            out.append((i, int(round(y / G)))); y += sgn * G
    return out

def own_mask(net):
    m = [np.zeros((NY, NX), bool), np.zeros((NY, NX), bool)]
    for p in pads:
        if p['net'] != net: continue
        for l in pad_layers(p):
            for (i, j, _) in pad_cells(p, l):
                if 0 <= i < NX and 0 <= j < NY: m[l][j, i] = True
        for (i, j) in escape_cells(p):
            if 0 <= i < NX and 0 <= j < NY: m[0][j, i] = True
    return m

def fanout_gnd(padf):
    """Give every SMD ground pad its own via before routing, so signals route around it."""
    vias, tracks = [], []
    for p in pads:
        if p['net'] != 'GND' or not p['smd']: continue
        cx, cy = FPC[p['ref']]
        ux, uy = p['x'] - cx, p['y'] - cy
        n = math.hypot(ux, uy) or 1.0; ux, uy = ux / n, uy / n
        cands = []
        for ang in (0, 45, -45, 90, -90, 135, -135, 180):
            a = math.radians(ang)
            dx, dy = ux * math.cos(a) - uy * math.sin(a), ux * math.sin(a) + uy * math.cos(a)
            for dist in (1.3, 1.6, 2.0, 2.5):
                x, y = round((p['x'] + dx * dist) / G) * G, round((p['y'] + dy * dist) / G) * G
                cands.append((abs(ang) * 0.02 + dist, x, y))
        cands.sort()
        f0 = padf.foreign('GND', 0); f1 = padf.foreign('GND', 1)
        for _, x, y in cands:
            i, j = int(round(x / G)), int(round(y / G))
            if not (0 <= i < NX and 0 <= j < NY): continue
            if (f0[j, i] >= VIA_R + CLR + 0.1 and f1[j, i] >= VIA_R + CLR + 0.1 and EDGED[j, i] >= VIA_R + EDGE
                    and HOLES[j, i] >= VIA_DRILL / 2 + 0.35 and all(math.hypot(x - vx, y - vy) >= 0.9 for vx, vy in vias)):
                # the stub must also clear foreign pads
                ok = True
                for k in range(1, 9):
                    t = k / 8; sx, sy = p['x'] + (x - p['x']) * t, p['y'] + (y - p['y']) * t
                    ii, jj = int(round(sx / G)), int(round(sy / G))
                    if f0[jj, ii] < 0.2 + CLR + 0.15 and not inside_pad(p, sx, sy, 0): ok = False; break
                if not ok: continue
                vias.append((x, y)); tracks.append((p['x'], p['y'], x, y, 0.4))
                for l in (0, 1): padf.stamp('GND', l, 'circ', (x, y, VIA_R))
                padf.stamp('GND', 0, 'seg', (p['x'], p['y'], x, y, 0.2))
                stamp_hole(x, y, VIA_DRILL / 2)
                break
    return vias, tracks

def run(order, skip=('GND',)):
    padf, trkf = Field(), Field(); build_static(padf); field = (padf, trkf)
    gv, gt = fanout_gnd(padf)
    result, failed = {}, []
    result['__fanout__'] = (gt, gv)
    for net in order:
        if net in skip or net.startswith('__'): continue
        hw = NET_W.get(net, SIG_W) / 2
        r = route_net(field, net, hw, own_mask(net))
        if r is None:
            failed.append(net); print('  fail', net, flush=True); continue
        segs, vias = r
        result[net] = (segs, vias, hw * 2)
        for (x0, y0, x1, y1, l) in segs: trkf.stamp(net, l, 'seg', (x0, y0, x1, y1, hw))
        for (x, y) in vias:
            for l in (0, 1): trkf.stamp(net, l, 'circ', (x, y, VIA_R))
            stamp_hole(x, y, VIA_DRILL / 2)
    return result, failed, field

if __name__ == '__main__':
    def span(n):
        ps = [p for p in pads if p['net'] == n]
        return (max(p['x'] for p in ps) - min(p['x'] for p in ps)) + (max(p['y'] for p in ps) - min(p['y'] for p in ps))
    power = [n for n in ['V12_IN', 'V12_FU', 'V12_F', 'V12_SW', 'COIL_IN', 'EST_OUT', 'LOGIC_IN', '+5V'] if n in nets]
    sig = sorted([n for n in nets if n not in power and n != 'GND'], key=span)
    order = power + sig
    random.seed(1)
    best = None
    for attempt in range(8):
        res, failed, field = run(order)
        print('attempt', attempt, 'failed', failed, flush=True)
        if best is None or len(failed) < len(best[1]): best = (res, failed, list(order))
        if not failed: break
        failed = [f for f in failed if f not in power]
        order = power + failed + [n for n in sig if n not in failed]
        if attempt >= 3:
            rest = [n for n in order if n not in power and n not in failed]; random.shuffle(rest)
            order = power + failed + rest
    res, failed, order = best
    fan_t, fan_v = res.pop('__fanout__')
    json.dump({'routes': {k: [v[0], v[1], v[2]] for k, v in res.items()}, 'failed': failed, 'order': order,
               'fanout_tracks': fan_t, 'fanout_vias': fan_v}, open('routes.json', 'w'))
    print('done, failed:', failed)
