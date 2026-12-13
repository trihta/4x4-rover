# JLCPCB outputs: gerbers, drill, BOM and CPL (top-side SMD parts with LCSC numbers).
import re as _re
JLC_ROT = [(r'^SOIC-', 270), (r'^MSOP-', 270), (r'^TSSOP-', 270), (r'^SOT-23', 180), (r'^TO-252', 180)]   # TO-252 180: seen in the PDB preview (gate dot on the tab)
PART_ROT = {'C3018': 270, 'C841114': 180, 'C98732': 270, 'C5665': 270, 'C3405': 270, 'C2905423': 90, 'C2897371': 90, 'C49257': 90, 'C131337': 180, 'C157991': 180, 'C144395': 180, 'C157972': 180}   # (JST: models checked in the carrier preview by the side of the corner slots)  # per JLCPCB preview: LGE SMAJ10A model turned 180; XT60PW-M and 2x5 box header models turned 90 (rotate clockwise)
def jlc_rot(f):
    n = str(f.GetFPID().GetLibItemName())
    return next((d for pat, d in JLC_ROT if _re.match(pat, n)), 0)
import csv, os, subprocess, sys, zipfile
import pcbnew
sys.path.insert(0, '.')
from design import P
brd = sys.argv[1] if len(sys.argv) > 1 else 'bdb_routed.kicad_pcb'
os.makedirs('out/gerbers', exist_ok=True)
layers = 'F.Cu,B.Cu,F.Paste,B.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts'
subprocess.run(['kicad-cli', 'pcb', 'export', 'gerbers', '--layers', layers, '--subtract-soldermask',
                '--no-x2', '--use-drill-file-origin', '-o', 'out/gerbers/', brd], check=True, capture_output=True)
subprocess.run(['kicad-cli', 'pcb', 'export', 'drill', '--format', 'excellon', '--excellon-separate-th',
                '--generate-map', '--map-format', 'gerberx2', '-o', 'out/gerbers/', brd], check=True, capture_output=True)
with zipfile.ZipFile('out/BDB-1_gerbers.zip', 'w', zipfile.ZIP_DEFLATED) as z:
    for f in sorted(os.listdir('out/gerbers')):
        z.write(os.path.join('out/gerbers', f), f)
b = pcbnew.LoadBoard(brd)
groups = {}
with open('out/BDB-1_CPL.csv', 'w', newline='') as fh:
    w = csv.writer(fh); w.writerow(['Designator', 'Mid X', 'Mid Y', 'Layer', 'Rotation'])
    for f in b.GetFootprints():
        ref = f.GetReference(); p = P.get(ref)
        if not p or not p['lcsc']: continue
        x, y = pcbnew.ToMM(f.GetPosition().x), pcbnew.ToMM(f.GetPosition().y)
        if str(f.GetFPID().GetLibItemName()).startswith('TO-252'):
            xs = [pcbnew.ToMM(pd.GetPosition().x) for pd in f.Pads()]; ys = [pcbnew.ToMM(pd.GetPosition().y) for pd in f.Pads()]
            x, y = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
        w.writerow([ref, f'{x:.3f}mm', f'{-y:.3f}mm', 'Top', f'{(f.GetOrientationDegrees() + jlc_rot(f) + PART_ROT.get(p["lcsc"], 0)) % 360:.0f}'])
        key = (p['val'], p['fp'], p['lcsc']); groups.setdefault(key, []).append(ref)
with open('out/BDB-1_BOM.csv', 'w', newline='') as fh:
    w = csv.writer(fh); w.writerow(['Comment', 'Designator', 'Footprint', 'LCSC Part #'])
    for (val, fp, lcsc), refs in sorted(groups.items(), key=lambda k: k[1][0]):
        w.writerow([val, ','.join(sorted(refs, key=lambda r: (r.rstrip('0123456789'), int(r.lstrip('ABCDEFGHIJKLMNOPQRSTUVWXYZ'))))), fp, lcsc])
hand = sorted((r, p['val'], p['fp']) for r, p in P.items() if not p['lcsc'] and not r.startswith('H'))
with open('out/BDB-1_hand_solder.csv', 'w', newline='') as fh:
    w = csv.writer(fh); w.writerow(['Ref', 'Part', 'Footprint']); w.writerows(hand)
print('exported', len(groups), 'BOM lines', len(hand), 'hand-soldered parts')
