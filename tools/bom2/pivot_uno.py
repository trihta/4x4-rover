# Recalculate the workbook in LibreOffice and add a real pivot table (DataPilot) sheet "Pivot".
import sys, time, subprocess, uno
from com.sun.star.beans import PropertyValue
from com.sun.star.table import CellAddress, CellRangeAddress
src, dst = sys.argv[1], sys.argv[2]
p = subprocess.Popen(["soffice", "--headless", "--norestore", "--nologo",
                      '--accept=socket,host=127.0.0.1,port=2002;urp;'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
ctx = None
for _ in range(60):
    try:
        local = uno.getComponentContext()
        res = local.ServiceManager.createInstanceWithContext("com.sun.star.bridge.UnoUrlResolver", local)
        ctx = res.resolve("uno:socket,host=127.0.0.1,port=2002;urp;StarOffice.ComponentContext"); break
    except Exception: time.sleep(0.5)
smgr = ctx.ServiceManager
desk = smgr.createInstanceWithContext("com.sun.star.frame.Desktop", ctx)
def pv(n, v): x = PropertyValue(); x.Name = n; x.Value = v; return x
doc = desk.loadComponentFromURL(uno.systemPathToFileUrl(src), "_blank", 0, (pv("Hidden", True),))
doc.calculateAll()
sheets = doc.Sheets
allp = sheets.getByName("All parts")
cur = allp.createCursor(); cur.gotoEndOfUsedArea(False)
last_row = cur.RangeAddress.EndRow
sheets.insertNewByName("Pivot", 2)
piv = sheets.getByName("Pivot")
piv.getCellByPosition(0, 0).String = "Pivot table: committed vs open, by status and phase (refresh after editing: right-click > Refresh)"
tables = piv.DataPilotTables
d = tables.createDataPilotDescriptor()
rng = CellRangeAddress(); rng.Sheet = sheets.getByName("All parts").RangeAddress.Sheet
rng.StartColumn = 0; rng.StartRow = 0; rng.EndColumn = 9; rng.EndRow = last_row
d.SourceRange = rng
from com.sun.star.sheet.DataPilotFieldOrientation import ROW, COLUMN, DATA
from com.sun.star.sheet.GeneralFunction import SUM
fields = d.DataPilotFields
names = [fields.getByIndex(i).Name for i in range(fields.Count)]
def f(n): return fields.getByIndex(names.index(n))
f("Ordered?").Orientation = ROW
f("Status").Orientation = ROW
f("Phase").Orientation = COLUMN
tot = f("Total (€)"); tot.Orientation = DATA; tot.Function = SUM
addr = CellAddress(); addr.Sheet = piv.RangeAddress.Sheet; addr.Column = 0; addr.Row = 2
tables.insertNewByName("StatusPivot", addr, d)
doc.calculateAll()
doc.storeToURL(uno.systemPathToFileUrl(dst), (pv("FilterName", "Calc MS Excel 2007 XML"),))
doc.close(True)
try: desk.terminate()
except Exception: pass
p.wait(timeout=30)
print("ok", last_row)
