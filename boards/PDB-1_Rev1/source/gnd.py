# Ground: a via next to every GND pad (short top track), plus stitching vias.
import json, math, sys
import numpy as np
sys.path.insert(0, '.')
import router as R
from design import ANT_KEEPOUT as ANT
from router import G, NX, NY, CLR, MARGIN, VIA_R, VIA_DRILL, EDGE, EDGED, HOLES, stamp_hole, pads, pad_layers
src = sys.argv[1] if len(sys.argv) > 1 else 'routes.json'
D = json.load(open(src))
field = R.Field(); R.build_static(field)
for net, (segs, vias, w) in D['routes'].items():
    for (x0, y0, x1, y1, l) in segs: field.stamp(net, l, 'seg', (x0, y0, x1, y1, w / 2))
    for (x, y) in vias:
        for l in (0, 1): field.stamp(net, l, 'circ', (x, y, VIA_R))
        stamp_hole(x, y, VIA_DRILL / 2)
gvias, gtracks = list(map(tuple, D.get('fanout_vias', []))), [tuple(t) for t in D.get('fanout_tracks', [])]
for (x, y) in gvias:
    for l in (0, 1): field.stamp('GND', l, 'circ', (x, y, VIA_R))
    stamp_hole(x, y, VIA_DRILL / 2)
for t in gtracks: field.stamp('GND', 0, 'seg', (t[0], t[1], t[2], t[3], t[4] / 2))
fanned = {(round(t[0], 3), round(t[1], 3)) for t in gtracks}
f0 = field.foreign('GND', 0); f1 = field.foreign('GND', 1)
fallback = []
def via_ok(i, j):
    return (f0[j, i] >= VIA_R + CLR + MARGIN and f1[j, i] >= VIA_R + CLR + MARGIN and EDGED[j, i] >= VIA_R + EDGE
            and HOLES[j, i] >= VIA_DRILL / 2 + 0.3)
def seg_ok(x0, y0, x1, y1, hw):
    # sample along the segment; every sample must clear foreign copper with the grid error added
    n = max(2, int(math.hypot(x1 - x0, y1 - y0) / (G / 4)) + 1)
    for k in range(n + 1):
        t = k / n; x = x0 + (x1 - x0) * t; y = y0 + (y1 - y0) * t
        i, j = int(round(x / G)), int(round(y / G))
        if f0[j, i] < hw + CLR + 0.2: return False
    return True
def add_via(x, y):
    gvias.append((x, y)); stamp_hole(x, y, VIA_DRILL / 2)
    field.stamp('GND', 0, 'circ', (x, y, VIA_R)); field.stamp('GND', 1, 'circ', (x, y, VIA_R))
for p in pads:
    if p['net'] != 'GND' or not p['smd']: continue
    if (round(p['x'], 3), round(p['y'], 3)) in fanned: continue
    best = None
    ci, cj = int(round(p['x'] / G)), int(round(p['y'] / G))
    for dj in range(-16, 17):
        for di in range(-16, 17):
            i, j = ci + di, cj + dj
            if not (0 <= i < NX and 0 <= j < NY) or not via_ok(i, j): continue
            x, y = i * G, j * G
            d = math.hypot(x - p['x'], y - p['y'])
            if d < 0.9: continue
            if any(math.hypot(x - vx, y - vy) < 1.0 for vx, vy in gvias):
                if d < 2.6 and seg_ok(p['x'], p['y'], x, y, 0.2):
                    best = (0, x, y, True); break
                continue
            if seg_ok(p['x'], p['y'], x, y, 0.2) and (best is None or d < best[0]):
                best = (d, x, y, False)
        if best and best[0] == 0: break
    if best is None:
        fallback.append(p); continue
    _, x, y, existing = best
    if not existing:
        add_via(x, y)
    gtracks.append((p['x'], p['y'], x, y, 0.4))
    field.stamp('GND', 0, 'seg', (p['x'], p['y'], x, y, 0.2))
    f0 = field.foreign('GND', 0)
# pads that found no via nearby: route them to the ground network with A*
for p in fallback:
    hw = 0.15; need = hw + CLR + MARGIN
    free = []
    for l in (0, 1):
        fl = field.foreign('GND', l)
        free.append((fl >= need) & (EDGED >= hw + EDGE))
    own = R.own_mask('GND')
    free = [free[0] | own[0], free[1] | own[1]]
    via_m = np.vectorize(lambda a: a)(np.zeros(1))
    f0 = field.foreign('GND', 0); f1 = field.foreign('GND', 1)
    vok = (f0 >= VIA_R + CLR + MARGIN) & (f1 >= VIA_R + CLR + MARGIN) & (EDGED >= VIA_R + EDGE) & (HOLES >= VIA_DRILL / 2 + 0.3)
    goals = set()
    for (vx, vy) in gvias:
        i, j = int(round(vx / G)), int(round(vy / G))
        goals.update({(i, j, 0), (i, j, 1)})
    for q in pads:
        if q['net'] == 'GND' and not q['smd'] and q is not p:
            for l in (0, 1): goals.update(R.pad_cells(q, l))
    starts = R.pad_cells(p, 0)
    gx, gy = p['x'], p['y']
    path = R.astar(starts, goals, (gx, gy), free, vok)
    if path is None:
        print('no ground path for', p['ref'], p['num']); continue
    for a, b2 in zip(path, path[1:]):
        if a[2] != b2[2]: add_via(a[0] * G, a[1] * G)
        else:
            seg = (a[0] * G, a[1] * G, b2[0] * G, b2[1] * G)
            if a[2] == 0: gtracks.append(seg + (0.3,))
            else: D.setdefault('gnd_btracks', []).append(seg + (0.3,))
            field.stamp('GND', a[2], 'seg', seg + (hw,))
    print('ground path for', p['ref'], p['num'], len(path))
# stitching grid
for j in range(int(2 / G), NY - int(2 / G), int(6 / G)):
    for i in range(int(2 / G), NX - int(2 / G), int(6 / G)):
        kx0, ky0, kx1, ky1 = ANT or (-99, -99, -98, -98)
        if kx0 - 1 <= i * G <= kx1 + 1 and ky0 - 1 <= j * G <= ky1 + 1: continue
        if via_ok(i, j) and all(math.hypot(i * G - vx, j * G - vy) > 4.5 for vx, vy in gvias):
            add_via(i * G, j * G)
D['gnd_vias'] = gvias; D['gnd_tracks'] = gtracks
json.dump(D, open('routes_gnd.json', 'w'))
print('gnd vias', len(gvias), 'gnd tracks', len(gtracks))
