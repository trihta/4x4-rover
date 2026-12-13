import json, sys, pcbnew
sys.path.insert(0, '.')
import design as D
mm = pcbnew.FromMM
b = pcbnew.LoadBoard('pdb.kicad_pcb')
R = json.load(open(sys.argv[1] if len(sys.argv) > 1 else 'routes.json'))
nets = {n.GetNetname(): n for n in b.GetNetInfo().NetsByName().values()} if False else None
ni = b.GetNetInfo()
def net(name): return b.FindNet(name)
for t in list(b.GetTracks()): b.Remove(t)
for name, (segs, vias, w) in R['routes'].items():
    n = net(name)
    for (x0, y0, x1, y1, l) in segs:
        t = pcbnew.PCB_TRACK(b); t.SetStart(pcbnew.VECTOR2I(mm(x0), mm(y0))); t.SetEnd(pcbnew.VECTOR2I(mm(x1), mm(y1)))
        t.SetWidth(mm(w)); t.SetLayer(pcbnew.F_Cu if l == 0 else pcbnew.B_Cu); t.SetNet(n); b.Add(t)
    for (x, y) in vias:
        v = pcbnew.PCB_VIA(b); v.SetPosition(pcbnew.VECTOR2I(mm(x), mm(y))); v.SetWidth(mm(0.6)); v.SetDrill(mm(0.3))
        v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu); v.SetNet(n); b.Add(v)
for (x, y) in R.get('gnd_vias', []):
    v = pcbnew.PCB_VIA(b); v.SetPosition(pcbnew.VECTOR2I(mm(x), mm(y))); v.SetWidth(mm(0.6)); v.SetDrill(mm(0.3))
    v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu); v.SetNet(net('GND')); b.Add(v)
for (x0, y0, x1, y1, w) in R.get('gnd_tracks', []):
    t = pcbnew.PCB_TRACK(b); t.SetStart(pcbnew.VECTOR2I(mm(x0), mm(y0))); t.SetEnd(pcbnew.VECTOR2I(mm(x1), mm(y1)))
    t.SetWidth(mm(w)); t.SetLayer(pcbnew.F_Cu); t.SetNet(net('GND')); b.Add(t)
for (x0, y0, x1, y1, w) in R.get('gnd_btracks', []):
    t = pcbnew.PCB_TRACK(b); t.SetStart(pcbnew.VECTOR2I(mm(x0), mm(y0))); t.SetEnd(pcbnew.VECTOR2I(mm(x1), mm(y1)))
    t.SetWidth(mm(w)); t.SetLayer(pcbnew.B_Cu); t.SetNet(net('GND')); b.Add(t)
# ground pours on both layers
for z in list(b.Zones()): b.Remove(z)

# keep copper pour away from the M3 screw heads / standoffs
import math as _m
for f in b.GetFootprints():
    if not f.GetReference().startswith('H'): continue
    hx, hy = pcbnew.ToMM(f.GetPosition().x), pcbnew.ToMM(f.GetPosition().y)
    kz = pcbnew.ZONE(b); kz.SetIsRuleArea(True); kz.SetDoNotAllowCopperPour(True)
    kz.SetDoNotAllowTracks(True); kz.SetDoNotAllowVias(True); kz.SetDoNotAllowPads(False); kz.SetDoNotAllowFootprints(False)
    kls = pcbnew.LSET(); kls.AddLayer(pcbnew.F_Cu); kls.AddLayer(pcbnew.B_Cu); kz.SetLayerSet(kls)
    ko = kz.Outline(); ko.NewOutline()
    for i in range(24): ko.Append(mm(hx + 3.6 * _m.cos(i * _m.pi / 12)), mm(hy + 3.6 * _m.sin(i * _m.pi / 12)))
    b.Add(kz)
W, H = D.W, D.H
for layer in (pcbnew.F_Cu, pcbnew.B_Cu):
    z = pcbnew.ZONE(b); z.SetLayer(layer); z.SetNet(net('GND'))
    o = z.Outline(); o.NewOutline()
    for (x, y) in [(0.2, 0.2), (W - 0.2, 0.2), (W - 0.2, H - 0.2), (0.2, H - 0.2)]: o.Append(mm(x), mm(y))
    z.SetLocalClearance(mm(0.3)); z.SetMinThickness(mm(0.25))
    z.SetThermalReliefGap(mm(0.3)); z.SetThermalReliefSpokeWidth(mm(0.4))
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_FULL); z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    b.Add(z)
for (zn, zl, (x0, y0, x1, y1)) in D.ZONES:
    for l in zl:
        z = pcbnew.ZONE(b); z.SetLayer(pcbnew.F_Cu if l == 0 else pcbnew.B_Cu); z.SetNet(net(zn))
        o = z.Outline(); o.NewOutline()
        for (x, y) in [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]: o.Append(mm(x), mm(y))
        z.SetLocalClearance(mm(0.3)); z.SetMinThickness(mm(0.25)); z.SetAssignedPriority(1)
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_FULL); z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
        b.Add(z)
for (vn, x, y) in D.VIAS:
    v = pcbnew.PCB_VIA(b); v.SetPosition(pcbnew.VECTOR2I(mm(x), mm(y))); v.SetWidth(mm(0.6)); v.SetDrill(mm(0.3))
    v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu); v.SetNet(net(vn)); b.Add(v)
def txt(s, x, y, size=1.0, rot=0, layer=pcbnew.F_SilkS, bold=False):
    t = pcbnew.PCB_TEXT(b); t.SetText(s); t.SetPosition(pcbnew.VECTOR2I(mm(x), mm(y))); t.SetLayer(layer)
    t.SetTextSize(pcbnew.VECTOR2I(mm(size), mm(size))); t.SetTextThickness(mm(max(0.15, size * 0.15))); t.SetBold(bold)
    t.SetTextAngleDegrees(rot); b.Add(t)
def line(x0, y0, x1, y1, layer=pcbnew.F_SilkS, w=0.15):
    s = pcbnew.PCB_SHAPE(b); s.SetShape(pcbnew.SHAPE_T_SEGMENT); s.SetLayer(layer)
    s.SetStart(pcbnew.VECTOR2I(mm(x0), mm(y0))); s.SetEnd(pcbnew.VECTOR2I(mm(x1), mm(y1))); s.SetWidth(mm(w)); b.Add(s)
# references small, values hidden
for f in b.GetFootprints():
    r = f.Reference(); r.SetTextSize(pcbnew.VECTOR2I(mm(0.8), mm(0.8))); r.SetTextThickness(mm(0.15))
    f.Value().SetVisible(False)
    if f.GetReference()[0] in 'JFH': r.SetVisible(False)
# ---- silkscreen labels
for name, c in D.COLS:
    xk = c - 2.54
    txt(name, xk + 2.54, 72.6, 0.9, bold=True)
    txt('-', xk, 75.2, 1.2); txt('+', xk + 5.08, 75.2, 1.2)
for ref, p in D.P.items():
    if ref.startswith('F'):
        txt(ref + ' ' + p['val'].split()[-1], p['x'] - 1.7, 26.9 if ref != 'F1' else p['y'] + 4.96, 0.9, 90, bold=True)
txt('12V IN', 15.5, 72.0, 0.9, bold=True)
# one label under each Pololu pin, taken from the pad positions (pad 1 = VIN is on the right)
_j2 = b.FindFootprintByReference('J2')
for _p in _j2.Pads():
    txt({'1': 'VIN', '2': 'GND', '3': 'VOUT'}[_p.GetNumber()], pcbnew.ToMM(_p.GetPosition().x), 12.9, 0.8)
txt('POLOLU', 7.4, 7.0, 0.8, 90)
_u1 = b.FindFootprintByReference('U1')
_u1.Reference().SetPosition(pcbnew.VECTOR2I(pcbnew.FromMM(123.2), pcbnew.FromMM(36.3))); _u1.Reference().SetTextAngleDegrees(0)
for _p in _u1.Pads():
    txt({'1': 'IN', '2': 'GND', '3': 'OUT'}[_p.GetNumber()], pcbnew.ToMM(_p.GetPosition().x) - 2.8, pcbnew.ToMM(_p.GetPosition().y), 0.8)

txt('E-STOP NC LOOP', 37.5, 12.9, 0.8)
txt('CTRL <- carrier J13 (IDC 10, 1:1)', 69.1, 13.0 - 0.6, 0.8)
txt('1', 62.2, 8.0, 0.8)
txt('5V OUT', 121.75, 66.3, 0.8); txt('+  -', 121.75, 76.6, 0.8)
txt('BUS', 5.0, 13.4, 0.8); txt('5V', 126.0, 58.0, 0.8)
txt('ROVER POWER DISTRIBUTION', 75.0, 64.0 + 6.4, 0.9, bold=True) if False else None
txt('PDB-1 R1 2026-11', 8.2, 55.9, 0.8)
txt('ROVER PDB', 8.2, 54.4, 0.9, bold=True)
txt('MAX 8A TOTAL', 8.2, 57.4, 0.8)
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
pcbnew.SaveBoard('pdb_routed.kicad_pcb', b)
print('saved')
