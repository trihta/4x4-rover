import subprocess, sys, os
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
import pcbnew
brd, name, W, H = sys.argv[1], sys.argv[2], float(sys.argv[3]), float(sys.argv[4])
PX = 20  # px per mm
vw, vh = int(W * PX) + 60, int(H * PX) + 60
def layer_png(layers, side, tag):
    svg = f'{name}_{side}_{tag}.svg'; png = svg[:-4] + '.png'
    cmd = ['kicad-cli', 'pcb', 'export', 'svg', '--layers', layers + ',Edge.Cuts', '--black-and-white', '--exclude-drawing-sheet',
           '--page-size-mode', '2', '--drill-shape-opt', '0', '-o', svg, brd]
    if side == 'bot': cmd.insert(4, '--mirror')
    subprocess.run(cmd, capture_output=True)
    subprocess.run(['node', '../pdb/svg2png.js', svg, png, str(vw), str(vh)], check=True)
    a = np.asarray(Image.open(png).convert('L')) < 128
    return a
b = pcbnew.LoadBoard(brd); mm = pcbnew.ToMM
for side in ('top', 'bot'):
    cu = 'F.Cu' if side == 'top' else 'B.Cu'; mk = 'F.Mask' if side == 'top' else 'B.Mask'; sk = 'F.SilkS' if side == 'top' else 'B.SilkS'
    edge = layer_png('', side, 'edge') if False else None
    e = layer_png('Edge.Cuts'.replace('Edge.Cuts', 'User.9'), side, 'edge')  # Edge.Cuts only (User.9 is empty)
    ys, xs = np.where(e); x0, x1, y0, y1 = xs.min(), xs.max(), ys.min(), ys.max()
    sx = (x1 - x0) / W; sy = (y1 - y0) / H
    copper = layer_png(cu, side, 'cu') & ~e
    mask = layer_png(mk, side, 'mask') & ~e
    silk = layer_png(sk, side, 'silk') & ~e
    hgt, wid = e.shape
    # board area: flood from the centre inside the outline
    im = Image.fromarray((~e * 255).astype(np.uint8)).copy(); ImageDraw.floodfill(im, (wid // 2, hgt // 2), 128)
    board = np.asarray(im) == 128
    board = board | (np.asarray(Image.fromarray(board.astype(np.uint8) * 255).filter(ImageFilter.MaxFilter(5))) > 0)
    out = np.zeros((hgt, wid, 3), np.uint8); out[:] = (236, 238, 234)
    out[board] = (22, 84, 48)                       # FR4 under green mask
    out[board & copper] = (40, 118, 66)             # copper under mask
    pad = board & copper & mask
    out[pad] = (214, 214, 206)                      # HASL pads
    out[board & mask & ~copper] = (196, 186, 150)   # bare FR4 in mask openings
    out[board & silk & ~mask] = (245, 245, 240)     # silkscreen
    img = Image.fromarray(out); d = ImageDraw.Draw(img)
    def P(x, y):
        if side == 'bot': x = W - x
        return x0 + x * sx, y0 + y * sy
    holes = []
    for f in b.GetFootprints():
        for p in f.Pads():
            if p.GetDrillSize().x > 0: holes.append((mm(p.GetPosition().x), mm(p.GetPosition().y), mm(p.GetDrillSize().x), mm(p.GetDrillSize().y), p.GetOrientationDegrees()))
    for t in b.GetTracks():
        if t.GetClass() == 'PCB_VIA': holes.append((mm(t.GetPosition().x), mm(t.GetPosition().y), mm(t.GetDrillValue()), mm(t.GetDrillValue()), 0))
    for (x, y, dx, dy, rot) in holes:
        cx, cy = P(x, y)
        if int(round(rot)) % 180 == 90: dx, dy = dy, dx
        rx, ry = dx / 2 * sx, dy / 2 * sy
        d.ellipse([cx - rx, cy - ry, cx + rx, cy + ry], fill=(28, 30, 28))
    img = img.crop((max(0, x0 - 20), max(0, y0 - 20), min(wid, x1 + 20), min(hgt, y1 + 20)))
    img.save(f'{name}_{side}.png')
    print(name, side, img.size)
