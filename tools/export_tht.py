# BOM + CPL variant that also asks JLCPCB to fit the through-hole parts.
import re as _re
JLC_ROT = [(r'^SOIC-', 270), (r'^MSOP-', 270), (r'^TSSOP-', 270), (r'^SOT-23', 180), (r'^TO-252', 180)]   # TO-252 180: seen in the PDB preview (gate dot on the tab)
PART_ROT = {'C3018': 270, 'C841114': 180, 'C98732': 270, 'C5665': 270, 'C3405': 270, 'C2905423': 90, 'C2897371': 90, 'C49257': 90, 'C131337': 180, 'C157991': 180, 'C144395': 180, 'C157972': 180}   # per JLCPCB preview: LGE SMAJ10A model turned 180; XT60PW-M and 2x5 box header models turned 90 (rotate clockwise)
import math as _math
PART_OFF = {'C98732': (-1.7, -3.1)}   # XT60PW-M: JLCPCB model origin is offset from the pin centre (mm, footprint frame); measured in the PDB preview
def part_off(lcsc, deg):
    dx, dy = PART_OFF.get(lcsc, (0.0, 0.0)); t = _math.radians(deg)
    return dx * _math.cos(t) + dy * _math.sin(t), -dx * _math.sin(t) + dy * _math.cos(t)
def jlc_rot(f):
    n = str(f.GetFPID().GetLibItemName())
    return next((d for pat, d in JLC_ROT if _re.match(pat, n)), 0)
import csv, sys, os, importlib.util, pcbnew
board_dir, brd, prefix = sys.argv[1:4]
THT = {
 'pcb': {**{r: 'C157991' for r in ('J3','J4','J5','J6','J7')}, 'J8':'C144394','J10':'C144394',
         **{r: 'C144395' for r in ('J15','J16','J20','J21')}, 'J19':'C144397','J12':'C157972','J14':'C157972',
         'J11':'C131337','J9':'C160315','J13':'C5665','J18':'C3405','J1':'C2905423','J2':'C2905423',
         'J17':'C2897371','J22':'C49257','SW1':'C393938','SW2':'C393938','BZ1':'C252941'},
 'bdb': {'J1':'C2689193', 'J2':'C2689193', 'J6':'C160315', 'R5':'C334297', 'R6':'C334297',
         **{f'F{i}': 'C19727305' for i in range(1, 7)},
         **{r: 'C5183929' for r in ['J3', 'J5'] + [f'J{i}' for i in range(11, 16)]}},
 'pdb': {'J1':'C98732', 'J2':'C474953', 'J4':'C5665', 'J5':'C131337', 'U1':'C18212380', 
         **{f'F{i}': 'C19727305' for i in range(1, 10)},   # XFCN XF-508P-B-B: Keystone 3568 clone (holes 9.80 x 3.40, body 16.0 x 6.7), in stock
         **{r: 'C5183929' for r in ['J3'] + [f'J{i}' for i in range(10, 18)]}},
}[board_dir]
sp = importlib.util.spec_from_file_location('d', os.path.join(board_dir, 'design.py')); D = importlib.util.module_from_spec(sp); sp.loader.exec_module(D)
b = pcbnew.LoadBoard(os.path.join(board_dir, brd)); m = pcbnew.ToMM
groups = {}
out = os.path.join(board_dir, 'out')
with open(f'{out}/{prefix}_CPL_with_THT.csv', 'w', newline='') as fh:
    w = csv.writer(fh); w.writerow(['Designator', 'Mid X', 'Mid Y', 'Layer', 'Rotation'])
    for f in sorted(b.GetFootprints(), key=lambda f: f.GetReference()):
        ref = f.GetReference(); p = D.P.get(ref)
        if not p: continue
        lcsc = p['lcsc'] or THT.get(ref)
        if not lcsc: continue
        if ref in THT or str(f.GetFPID().GetLibItemName()).startswith('TO-252'):   # origin not at the body centre: use the centre of the pads
            xs = [m(pd.GetPosition().x) for pd in f.Pads() if pd.GetNumber()]; ys = [m(pd.GetPosition().y) for pd in f.Pads() if pd.GetNumber()]
            x, y = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
        else:
            x, y = m(f.GetPosition().x), m(f.GetPosition().y)
        _ox, _oy = part_off(lcsc, f.GetOrientationDegrees()); x += _ox; y += _oy
        w.writerow([ref, f'{x:.3f}mm', f'{-y:.3f}mm', 'Top', f'{(f.GetOrientationDegrees() + jlc_rot(f) + PART_ROT.get(lcsc, 0)) % 360:.0f}'])
        val = p['val'] if ref not in THT else ({'J1': 'M5 PCB stud T54105100-1050', 'J2': 'M5 PCB stud T54105100-1050', 'R5': 'Cement resistor 22R 5W axial', 'R6': 'Cement resistor 22R 5W axial', 'J6': 'JST VH B2P-VH'}.get(ref) if board_dir == 'bdb' and ref in ('J1','J2','R5','R6','J6') else None) or {'F':'Mini blade fuse holder XF-508P-B-B','J':'connector','S':'tactile switch','B':'active buzzer 5V','U':'K7805-2000R3'}[ref[0]]
        groups.setdefault((val, p['fp'], lcsc), []).append(ref)
with open(f'{out}/{prefix}_BOM_with_THT.csv', 'w', newline='') as fh:
    w = csv.writer(fh); w.writerow(['Comment', 'Designator', 'Footprint', 'LCSC Part #'])
    for (val, fp, lcsc), refs in sorted(groups.items(), key=lambda k: k[1][0]):
        w.writerow([val, ','.join(refs), fp, lcsc])
left = sorted(r for r, p in D.P.items() if not p['lcsc'] and r not in THT and not r.startswith('H'))
print(prefix, len(groups), 'BOM lines; THT parts added:', len(THT), '; still by hand:', left or 'none')
