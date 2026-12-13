import sys, json, pcbnew
sys.path.insert(0, '.')
from design import P, W, H, L, NET_W
mm = pcbnew.FromMM
b = pcbnew.BOARD()
# 2-layer stackup defaults; design rules for JLC
ds = b.GetDesignSettings()
ds.m_TrackMinWidth = mm(0.15); ds.m_ViasMinSize = mm(0.5); ds.m_MinClearance = mm(0.15)
ds.m_NetSettings.m_DefaultNetClass.SetClearance(mm(0.15)) if hasattr(ds,'m_NetSettings') else None
nets = {}
def net(n):
    if n not in nets:
        ni = pcbnew.NETINFO_ITEM(b, n); b.Add(ni); nets[n] = ni
    return nets[n]
for ref, p in P.items():
    f = pcbnew.FootprintLoad(L + p['lib'] + '.pretty', p['fp'])
    f.SetReference(ref); f.SetValue(p['val'])
    f.SetPosition(pcbnew.VECTOR2I(mm(p['x']), mm(p['y'])))
    f.SetOrientationDegrees(p['rot'])
    f.SetLocalClearance(0)
    for pad in f.Pads(): pad.SetLocalClearance(0)
    b.Add(f)
    for pad in f.Pads():
        n = p['nets'].get(pad.GetNumber())
        if n: pad.SetNet(net(n))
    if p['lcsc']:
        f.SetField('LCSC', p['lcsc']) if hasattr(f, 'SetField') else None
# outline with 2 mm corner radius approximated by straight lines + arcs
def seg(x1, y1, x2, y2):
    s = pcbnew.PCB_SHAPE(b); s.SetShape(pcbnew.SHAPE_T_SEGMENT); s.SetLayer(pcbnew.Edge_Cuts)
    s.SetStart(pcbnew.VECTOR2I(mm(x1), mm(y1))); s.SetEnd(pcbnew.VECTOR2I(mm(x2), mm(y2))); s.SetWidth(mm(0.1)); b.Add(s)
def arc(cx, cy, sx, sy, ang):
    s = pcbnew.PCB_SHAPE(b); s.SetShape(pcbnew.SHAPE_T_ARC); s.SetLayer(pcbnew.Edge_Cuts)
    s.SetCenter(pcbnew.VECTOR2I(mm(cx), mm(cy))); s.SetStart(pcbnew.VECTOR2I(mm(sx), mm(sy)))
    s.SetArcAngleAndEnd(pcbnew.EDA_ANGLE(ang, pcbnew.DEGREES_T), True); s.SetWidth(mm(0.1)); b.Add(s)
r = 2.0
seg(r, 0, W - r, 0); seg(W, r, W, H - r); seg(W - r, H, r, H); seg(0, H - r, 0, r)
arc(W - r, r, W - r, 0, 90); arc(W - r, H - r, W, H - r, 90); arc(r, H - r, r, H, 90); arc(r, r, 0, r, 90)
pcbnew.SaveBoard('rcb.kicad_pcb', b)
# pad dump for the router
out = []
for f in b.GetFootprints():
    for pad in f.Pads():
        bb = pad.GetBoundingBox()
        out.append(dict(ref=f.GetReference(), num=pad.GetNumber(), net=pad.GetNetname(),
                        x=pcbnew.ToMM(pad.GetPosition().x), y=pcbnew.ToMM(pad.GetPosition().y),
                        bx0=pcbnew.ToMM(bb.GetLeft()), by0=pcbnew.ToMM(bb.GetTop()), bx1=pcbnew.ToMM(bb.GetRight()), by1=pcbnew.ToMM(bb.GetBottom()),
                        smd=pad.GetAttribute() == pcbnew.PAD_ATTRIB_SMD, npth=pad.GetAttribute() == pcbnew.PAD_ATTRIB_NPTH,
                        shape=pad.GetShape(), sx=pcbnew.ToMM(pad.GetSize().x), sy=pcbnew.ToMM(pad.GetSize().y),
                        drill=pcbnew.ToMM(pad.GetDrillSize().x), rot=pad.GetOrientationDegrees()))
json.dump(out, open('pads.json', 'w'))
# courtyard overlap check
cy = []
for f in b.GetFootprints():
    bb = f.GetBoundingBox(False, False)
    cy.append((f.GetReference(), pcbnew.ToMM(bb.GetLeft()), pcbnew.ToMM(bb.GetTop()), pcbnew.ToMM(bb.GetRight()), pcbnew.ToMM(bb.GetBottom())))
bad = []
for i in range(len(cy)):
    for j in range(i+1, len(cy)):
        a, c = cy[i], cy[j]
        if a[1] < c[3] and c[1] < a[3] and a[2] < c[4] and c[2] < a[4]:
            bad.append((a[0], c[0]))
print('overlaps', bad)
for c in cy:
    if c[1] < 0.3 or c[2] < 0.3 or c[3] > W - 0.3 or c[4] > H - 0.3: print('edge', c)
