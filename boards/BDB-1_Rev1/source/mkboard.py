import sys, json, pcbnew
sys.path.insert(0, '.')
from design import P, W, H, L, NET_W, STUD_SPOKE, STUD_GAP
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

def make_stud():
    """XFCN T54105100-1050 M5 PCB stud (LCSC C2689193), from the maker's drawing:
    U-shaped brass, top 10.5 (x) x 10.0 (y), height 10.5, 4 tabs 1.2 x 3.0 mm at (+-4.65, +-3.5),
    long side of each tab along y. Plated slots 1.6 x 3.4 mm, pads 3.2 x 5.0 mm."""
    f = pcbnew.FOOTPRINT(b)
    f.SetFPID(pcbnew.LIB_ID('Rover', 'XFCN_T54105100-1050_M5'))
    for (x, y) in ((-4.65, -3.5), (4.65, -3.5), (-4.65, 3.5), (4.65, 3.5)):
        pd = pcbnew.PAD(f); pd.SetNumber('1'); pd.SetAttribute(pcbnew.PAD_ATTRIB_PTH)
        pd.SetShape(pcbnew.PAD_SHAPE_ROUNDRECT); pd.SetRoundRectRadiusRatio(0.15)
        pd.SetSize(pcbnew.VECTOR2I(mm(3.2), mm(5.0)))
        pd.SetDrillShape(pcbnew.PAD_DRILL_SHAPE_OBLONG); pd.SetDrillSize(pcbnew.VECTOR2I(mm(1.6), mm(3.4)))
        pd.SetLayerSet(pcbnew.PAD.PTHMask())
        pd.SetPos0(pcbnew.VECTOR2I(mm(x), mm(y))); pd.SetPosition(pcbnew.VECTOR2I(mm(x), mm(y)))
        pd.SetZoneConnection(pcbnew.ZONE_CONNECTION_THERMAL)
        pd.SetThermalSpokeWidth(mm(STUD_SPOKE)); pd.SetThermalGap(mm(STUD_GAP))
        f.Add(pd)
    def rect(layer, x0, y0, x1, y1, w):
        for (a, b_) in (((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0))):
            sh = pcbnew.FP_SHAPE(f); sh.SetShape(pcbnew.SHAPE_T_SEGMENT); sh.SetLayer(layer)
            sh.SetStart(pcbnew.VECTOR2I(mm(a[0]), mm(a[1]))); sh.SetEnd(pcbnew.VECTOR2I(mm(b_[0]), mm(b_[1]))); sh.SetWidth(mm(w)); sh.SetLocalCoord(); f.Add(sh)
    rect(pcbnew.F_Fab, -5.25, -5.0, 5.25, 5.0, 0.1)
    rect(pcbnew.F_CrtYd, -5.75, -6.0, 5.75, 6.0, 0.05)
    # silk: the two open sides of the U only (pads cover the walls)
    for y in (-5.15, 5.15):
        sh = pcbnew.FP_SHAPE(f); sh.SetShape(pcbnew.SHAPE_T_SEGMENT); sh.SetLayer(pcbnew.F_SilkS)
        sh.SetStart(pcbnew.VECTOR2I(mm(-2.6), mm(y))); sh.SetEnd(pcbnew.VECTOR2I(mm(2.6), mm(y))); sh.SetWidth(mm(0.15)); sh.SetLocalCoord(); f.Add(sh)
    return f
for ref, p in P.items():
    if p['lib'] == '@STUD':
        f = make_stud()
    else:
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
pcbnew.SaveBoard('bdb.kicad_pcb', b)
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
