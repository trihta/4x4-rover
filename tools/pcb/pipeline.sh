set -e
python3 mkboard.py | grep overlaps
timeout 1500 python3 router.py 2>&1 | grep -E "attempt|done"
python3 gnd.py
python3 apply.py routes_gnd.json
python3 drc.py > /dev/null
echo "errors:"; grep -A1 "^\[" drc.txt | grep -B1 "Severity: error" | grep "^\[" | sed 's/(.*//' | sort | uniq -c
