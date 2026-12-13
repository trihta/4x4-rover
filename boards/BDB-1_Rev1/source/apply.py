import json, sys, pcbnew
sys.path.insert(0, '.')
import design as D
mm = pcbnew.FromMM
b = pcbnew.LoadBoard('bdb.kicad_pcb')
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
    for i in range(24): ko.Append(mm(hx + D.HOLE_KEEPOUT * _m.cos(i * _m.pi / 12)), mm(hy + D.HOLE_KEEPOUT * _m.sin(i * _m.pi / 12)))
    b.Add(kz)
W, H = D.W, D.H
for layer in (pcbnew.F_Cu, pcbnew.B_Cu):
    z = pcbnew.ZONE(b); z.SetLayer(layer); z.SetNet(net('GND'))
    o = z.Outline(); o.NewOutline()
    for (x, y) in [(0.2, 0.2), (W - 0.2, 0.2), (W - 0.2, H - 0.2), (0.2, H - 0.2)]: o.Append(mm(x), mm(y))
    z.SetLocalClearance(mm(D.ZONE_CLR)); z.SetMinThickness(mm(0.25))
    z.SetThermalReliefGap(mm(0.3)); z.SetThermalReliefSpokeWidth(mm(0.4))
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_FULL); z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    b.Add(z)
for (zn, zl, (x0, y0, x1, y1)) in D.ZONES:
    for l in zl:
        z = pcbnew.ZONE(b); z.SetLayer(pcbnew.F_Cu if l == 0 else pcbnew.B_Cu); z.SetNet(net(zn))
        o = z.Outline(); o.NewOutline()
        for (x, y) in [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]: o.Append(mm(x), mm(y))
        z.SetLocalClearance(mm(D.ZONE_CLR)); z.SetMinThickness(mm(0.25)); z.SetAssignedPriority(1)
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
for _r, (_x, _y) in {'R5': (52.0, 36.0), 'R6': (41.0, 36.0), 'D1': (111.0, 30.5)}.items():
    b.FindFootprintByReference(_r).Reference().SetPosition(pcbnew.VECTOR2I(mm(_x), mm(_y)))
# ---- silkscreen labels
YT = D.YT
for name, c in D.COLS:
    xk = c - 2.54
    txt(name, c, YT - 8.6, 1.0, bold=True)
    txt('-', xk, YT - 6.9, 1.4, bold=True); txt('+', xk + 5.08, YT - 6.9, 1.4, bold=True)
for ref, p in D.P.items():
    if ref.startswith('F'):
        txt(ref + ' ' + p['val'].split()[-1], p['x'] - 1.7, 27.0, 0.9, 90, bold=True)
txt('BUS+', 44.0, 1.9, 1.0, bold=True)
txt('M5 BUS+ from contactor', 44.0, 3.4, 0.8)
txt('BAT-  M5 battery minus', 44.0, 73.9, 0.9, bold=True)
txt('studs: max 2.4 Nm', 44.0, 75.6, 0.8)
txt('BAT+ IN', 116.0, 17.4, 0.9, 90, bold=True)
txt('contactor batt side', 114.6, 17.4, 0.8, 90)
txt('PRE <- PDB J11+', 117.0, 33.0, 0.8, 90)
txt('VBAT -> RCB J9', 117.0, 45.5, 0.8, 90)
txt('+', 123.0, 51.0, 1.2, bold=True)
txt('BAT', 97.5, 35.2, 0.8); txt('BUS', 54.0, 24.4, 0.8)
txt('PRECHARGE 2 x 22R 5W', 46.5, 44.0, 0.8, 90)
txt('ROVER BDB-1 R1 2026-11', 15.5, 50.0, 0.9, bold=True)
txt('42 V BATTERY SIDE', 15.5, 51.6, 0.8)
txt('58 V MINI FUSES ONLY', 15.5, 53.2, 0.8, bold=True)
txt('(Littelfuse 0997 series)', 15.5, 54.8, 0.8)
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
pcbnew.SaveBoard('bdb_routed.kicad_pcb', b)
print('saved')
