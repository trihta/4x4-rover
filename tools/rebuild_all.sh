set -e
S=/tmp/claude-0/-home-claude/131d44bb-3746-5a5e-bdeb-726138677842/scratchpad
cd $S
for b in pcb pdb; do n=$( [ $b = pcb ] && echo rcb || echo pdb ); kicad-cli pcb export svg --layers F.Cu,F.SilkS,Edge.Cuts --exclude-drawing-sheet --page-size-mode 2 -o site/${b}_top.svg $b/${n}_routed.kicad_pcb >/dev/null 2>&1; kicad-cli pcb export svg --layers B.Cu,Edge.Cuts --mirror --exclude-drawing-sheet --page-size-mode 2 -o site/${b}_bot.svg $b/${n}_routed.kicad_pcb >/dev/null 2>&1; kicad-cli pcb export svg --layers F.SilkS,F.Fab,Edge.Cuts --exclude-drawing-sheet --page-size-mode 2 -o site/${b}_asm.svg $b/${n}_routed.kicad_pcb >/dev/null 2>&1; done
cd site; for f in pcb_top pcb_bot pcb_asm; do node ../pdb/svg2png.js $f.svg $f.png 1800 1660; done; for f in pdb_top pdb_bot pdb_asm; do node ../pdb/svg2png.js $f.svg $f.png 1900 1260; done
python3 -c "
from PIL import Image
import glob
for f in glob.glob('p*_*.png'):
    im=Image.open(f).convert('RGB'); bb=Image.eval(im,lambda p:255-p).getbbox(); im=im.crop(bb); im.save(f[:-4]+'.jpg',quality=82)
"
python3 build.py; cd ../schem && python3 build.py >/dev/null && cp rover-schematic.html ../rover-schematic.html
cd $S/real && python3 render.py ../pcb/rcb_routed.kicad_pcb RCB-1 110 100 && python3 render.py ../pdb/pdb_routed.kicad_pcb PDB-1 130 85
cd $S && for d in pcb pdb; do (cd $d && rm -rf out && python3 export.py >/dev/null); done
python3 export_tht.py pcb rcb_routed.kicad_pcb RCB-1 && python3 export_tht.py pdb pdb_routed.kicad_pcb PDB-1
pack(){ src=$1; name=$2; pre=$3; brd=$4; rm -rf pkgtmp/$name; mkdir -p pkgtmp/$name/{jlcpcb,jlcpcb_with_through_hole,kicad,source,images}; cp $src/out/${pre}_gerbers.zip $src/out/${pre}_BOM.csv $src/out/${pre}_CPL.csv $src/out/${pre}_hand_solder.csv pkgtmp/$name/jlcpcb/; cp $src/out/${pre}_gerbers.zip $src/out/${pre}_BOM_with_THT.csv $src/out/${pre}_CPL_with_THT.csv pkgtmp/$name/jlcpcb_with_through_hole/; cp $src/${brd}_routed.kicad_pcb pkgtmp/$name/kicad/${pre}.kicad_pcb; cp $src/${brd}_routed.kicad_pro pkgtmp/$name/kicad/${pre}.kicad_pro; cp $src/drc.txt pkgtmp/$name/kicad/DRC_report.txt; cp $src/{design.py,router.py,astar.c,gnd.py,apply.py,mkboard.py,drc.py,export.py,pipeline.sh} pkgtmp/$name/source/; cp real/${pre}_top.png real/${pre}_bot.png pkgtmp/$name/images/; cp $5 pkgtmp/$name/README.md; (cd pkgtmp && rm -f /home/claude/$name.zip && zip -qr /home/claude/$name.zip $name); }
pack pcb RCB-1_Rev3 RCB-1 rcb pcb/README_rev3.md; pack pdb PDB-1_Rev1 PDB-1 pdb pdb/README.md
cp pcb/out/RCB-1_*_with_THT.csv pdb/out/PDB-1_*_with_THT.csv /home/claude/jlc_tht/
ls -la /home/claude/*.zip
