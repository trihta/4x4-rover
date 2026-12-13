set -e
python3 mkboard.py | grep overlaps
timeout 1500 python3 router.py 2>&1 | grep -E "attempt|done"
python3 gnd.py
python3 apply.py routes_gnd.json
cp bdb.kicad_pro bdb_routed.kicad_pro
python3 drc.py bdb_routed.kicad_pcb
echo "errors:"; grep -A1 "^\[" drc.txt | grep -B1 "Severity: error" | grep "^\[" | sed 's/(.*//' | sort | uniq -c
