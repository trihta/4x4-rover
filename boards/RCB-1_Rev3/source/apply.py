import json, sys, pcbnew
sys.path.insert(0, '.')
import design as D
mm = pcbnew.FromMM
b = pcbnew.LoadBoard('rcb.kicad_pcb')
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
# 42 V battery-sense net: keep the ground pour 0.8 mm away (IPC-2221 bare copper, 31-50 V)
import math as _m2
def _hv_keepout(poly_pts):
    kz = pcbnew.ZONE(b); kz.SetIsRuleArea(True); kz.SetDoNotAllowCopperPour(True)
    kz.SetDoNotAllowTracks(False); kz.SetDoNotAllowVias(False); kz.SetDoNotAllowPads(False); kz.SetDoNotAllowFootprints(False)
    kls = pcbnew.LSET(); kls.AddLayer(pcbnew.F_Cu); kls.AddLayer(pcbnew.B_Cu); kz.SetLayerSet(kls)
    ko = kz.Outline(); ko.NewOutline()
    for (x, y) in poly_pts: ko.Append(mm(x), mm(y))
    b.Add(kz)
HVM = 0.8
for f in b.GetFootprints():
    for p in f.Pads():
        if p.GetNetname() != 'VBAT_IN': continue
        bb = p.GetBoundingBox(); x0, y0, x1, y1 = [pcbnew.ToMM(v) for v in (bb.GetLeft(), bb.GetTop(), bb.GetRight(), bb.GetBottom())]
        _hv_keepout([(x0 - HVM, y0 - HVM), (x1 + HVM, y0 - HVM), (x1 + HVM, y1 + HVM), (x0 - HVM, y1 + HVM)])
for t in list(b.GetTracks()):
    if t.GetNetname() != 'VBAT_IN' or t.GetClass() == 'PCB_VIA': continue
    ax, ay, bx, by = [pcbnew.ToMM(v) for v in (t.GetStart().x, t.GetStart().y, t.GetEnd().x, t.GetEnd().y)]
    r = pcbnew.ToMM(t.GetWidth()) / 2 + HVM
    L = _m2.hypot(bx - ax, by - ay) or 1e-6; ux, uy = (bx - ax) / L, (by - ay) / L; nx, ny = -uy * r, ux * r
    _hv_keepout([(ax - ux * r + nx, ay - uy * r + ny), (bx + ux * r + nx, by + uy * r + ny), (bx + ux * r - nx, by + uy * r - ny), (ax - ux * r - nx, ay - uy * r - ny)])
for t in list(b.GetTracks()):
    if t.GetNetname() == 'VBAT_IN' and t.GetClass() == 'PCB_VIA':
        cx, cy = pcbnew.ToMM(t.GetPosition().x), pcbnew.ToMM(t.GetPosition().y); r = pcbnew.ToMM(t.GetWidth()) / 2 + HVM
        _hv_keepout([(cx + r * _m2.cos(i * _m2.pi / 8), cy + r * _m2.sin(i * _m2.pi / 8)) for i in range(16)])
# antenna keepout: no ground pour under the module's antenna end
ka = pcbnew.ZONE(b); ka.SetIsRuleArea(True); ka.SetDoNotAllowCopperPour(True)
ka.SetDoNotAllowTracks(False); ka.SetDoNotAllowVias(False); ka.SetDoNotAllowPads(False); ka.SetDoNotAllowFootprints(False)
ls = pcbnew.LSET(); ls.AddLayer(pcbnew.F_Cu); ls.AddLayer(pcbnew.B_Cu); ka.SetLayerSet(ls)
o = ka.Outline(); o.NewOutline()
x0, y0, x1, y1 = D.ANT_KEEPOUT
for (x, y) in [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]: o.Append(mm(x), mm(y))
b.Add(ka)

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
# module outline on F.Fab and silk arrows
mx = (D.MX_W + D.MX_E) / 2
txt('ESP32-S3-ETH', mx, 30, 1.0, 90)
txt('RJ45 / USB', mx, 2.2, 0.8)
line(mx - 1.5, 4.2, mx, 3.2); line(mx + 1.5, 4.2, mx, 3.2)
txt('VSYS', D.MX_E + 3.3, D.MY + 2.54, 0.8); txt('3V3', D.MX_E + 3.0, D.MY + 4 * 2.54 + 0.0, 0.8) if False else txt('3V3 pin 5', D.MX_E + 7.5, D.MY + 4 * 2.54 + 1.6, 0.8)
txt('IO38', D.MX_W - 2.8, D.MY + 6 * 2.54, 0.8, 90)
labels = {'J3': 'FL', 'J4': 'RL', 'J5': 'FR', 'J6': 'RR'}
for f in b.GetFootprints():
    ref = f.GetReference(); x, y = pcbnew.ToMM(f.GetPosition().x), pcbnew.ToMM(f.GetPosition().y)
    if ref in labels:
        fp = b.FindFootprintByReference(ref)
        pads = sorted([p for p in fp.Pads()], key=lambda p: int(p.GetNumber()))
        letter = {'PWM': 'P', 'SPD': 'S', 'GND': 'G', 'DIR': 'D', 'BRK': 'B'}
        for p in pads:
            nn = p.GetNetname(); ch = next((v for k, v in letter.items() if nn.startswith(k)), '?')
            txt(ch, pcbnew.ToMM(p.GetPosition().x) - 2.9, pcbnew.ToMM(p.GetPosition().y), 0.8)
        ys = [pcbnew.ToMM(p.GetPosition().y) for p in pads]
        fp.Reference().SetVisible(False)
        txt(ref + ' ' + labels[ref], pcbnew.ToMM(pads[0].GetPosition().x) - 4.4, sum(ys) / len(ys), 0.8, 90)
txt('5V IN', 4.0, 60.8, 0.8); txt('VBAT 42V!', 13.0, 98.7, 0.8); txt('AN IN', 4.0, 72.8, 0.8)
txt('iBUS', 24.0, 91.0, 0.8); txt('ESTOP BUMP', 38.0, 91.0, 0.8); txt('NTC 1-4', 57.75, 92.9, 0.8)
txt('PANEL', 82.75, 91.3, 0.8); txt('TO PDB J4', 100.4, 7.0, 0.8, 90); txt('POLOLU', 71.5, 8.6, 0.8)
txt('OLED', 41.75, 9.0, 0.8); txt('INA228', 57.75, 9.0, 0.8); txt('I2C', 41.75, 20.0, 0.8); txt('I2C', 59.75, 65.6, 0.8)
txt('IMU GY-521', 48.9, 41.0, 0.8); txt('ON', 62.25, 20.6, 0.8); txt('OFF', 67.25, 85.6, 0.8)
txt('ROVER CARRIER', 86.0, 45.6, 0.9, bold=True); txt('RCB-1 Rev 3  2026-11', 86.0, 47.6, 0.8)
# ESP32-S3-ETH body outline (72.8 x 21 mm, RJ45 end hangs over the top edge)
x0, x1, yb = mx - 10.5, mx + 10.5, D.MY + 48.26 + 3.5
line(x0, 0.6, x0, yb); line(x1, 0.6, x1, yb); line(x0, yb, x1, yb)
# GY-521 outline (body on the south side of its pin row)
line(38.4, 22.6, 59.4, 22.6); line(59.4, 22.6, 59.4, 39.4); line(59.4, 39.4, 38.4, 39.4); line(38.4, 39.4, 38.4, 22.6)
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
pcbnew.SaveBoard('rcb_routed.kicad_pcb', b)
print('saved')
