import sys, re, collections, pcbnew
b = pcbnew.LoadBoard(sys.argv[1] if len(sys.argv) > 1 else 'rcb_routed.kicad_pcb')
ok = pcbnew.WriteDRCReport(b, 'drc.txt', pcbnew.EDA_UNITS_MILLIMETRES, True)
t = open('drc.txt').read()
items = re.findall(r'^\[(\w+)\]: (.*)$', t, re.M)
print('report ok', ok)
print(collections.Counter(k for k, _ in items))
m = re.search(r'\*\* Found (\d+) unconnected', t); print('unconnected line:', m.group(0) if m else None)
