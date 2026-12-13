from openpyxl import Workbook
from openpyxl.styles import Font, PatternFill, Alignment, Border, Side
from openpyxl.comments import Comment

RON = 4.97  # RON per EUR, approximate, Nov 2026

# group, part, spec, qty, unit EUR, status, shop, url
P1 = [
 ("Drive","Hub motor pair, Robbo Hammer 350 W 36 V","'Both' option = left + right. Confirm with Robbo it is a pair",2,79,"Ordered","robbo.si","https://www.robbo.si/izdelek/motor-za-hoverboard-elektricno-rolko-robbo-hammer/"),
 ("Drive","BLDC controller ZS-X11H V1 (listed as BLDC 3 Phase 400W)","6-60 V, 400 W. Brake, direction, PWM on the screw terminals; speed pulse on the S pad (solder a wire). Turn the blue pot to minimum. 4 + 1 spare",5,16.52,"Ordered","AliExpress","https://a.aliexpress.com/_EGFjq78"),
 ("Drive","AliExpress order 1: shipping + import charges, less discounts","Order total 210.22 = items 174.02 + shipping 19.86 + import 24.41 - discounts 8.07",1,36.20,"Ordered","AliExpress",""),
 ("Frame","Profile 20x40 B-type slot 6","Side rails, 2 x 650 mm cut. Price per metre",1.3,8.91,"Shop price","motedis.es","https://www.motedis.es/en/Profile-20x40-B-Typ-Slot-6"),
 ("Frame","Profile 20x20 B-type slot 6","5 x 260 mm + 4 x 130 mm cut. Price per metre",1.82,4.67,"Shop price","motedis.es","https://www.motedis.es/en/Profile-20x20-B-type-slot-6"),
 ("Frame","T-nuts B-type slot 6, 100 pcs","Price checked on the M4 pack; choose the M5 variant",1,17.48,"Shop price","motedis.es","https://www.motedis.es/en/T-nut-B-type-slot-6-M4"),
 ("Frame","Corner gussets / angle brackets, 20 series","For all frame joints",24,0.80,"Estimate","motedis.es","https://www.motedis.es/en/Profile-20x20-B-type-slot-6"),
 ("Frame","M5 screw assortment","8-12 mm with washers",1,8,"Estimate","Hardware store",""),
 ("Frame","Deck plate, aluminium 3 mm","650 x 300 mm",1,30,"Estimate","Local metal shop",""),
 ("Suspension","Trailing arm flat bar 30 x 10, 6082-T6","4 x 200 mm",4,3,"Estimate","Local metal shop",""),
 ("Suspension","Pivot blocks + axle clamps, aluminium","4 pivot blocks 40x40x20 bored for 608, 4 clamps after measuring axles",1,25,"Estimate","Local metal shop",""),
 ("Suspension","Bearing 608-2RS","8 + 2 spare",10,0.80,"Estimate","Bearing shop",""),
 ("Suspension","M8 hardware","Pivot bolts, shock studs, nuts, washers, spacers",1,12,"Estimate","Hardware store",""),
 ("Suspension","Rear shock pair 65059, 6 mm shaft, for HPI Baja 5B/5T, Rovan, King Motor","2 per pack, found by you. Baja 5B rear = 137-207 mm, ~70 mm stroke (HPI spec); stock spring ~2.5 N/mm. Import charges may apply",2,36.22,"Ordered","AliExpress","https://a.aliexpress.com/_EwEJbM6"),
 ("Power","Battery: own e-bike pack 48 V (13S) G70, 17.5 Ah, with its charger","Owned (was on the Bafang 750 W, so the BMS handles >= 25 A). Firmware: cells 13, automatic max-duty limit for the 36 V motors (0.6), total current cap 24 A via the INA228 (raise if the label shows 30 A+). Needs D4 removed on the battery board (or the 48 V board below)",1,0,"Owned","",""),
 ("Power","Battery dock/base for the G70 pack, with discharge terminals","Wire it with 10 AWG to the MIDI fuse via the XT90. The pack stays removable and charges on the e-bike charger",1,20,"Estimate","E-bike shop / Amazon",""),
 ("Power","Remove D4 (SMCJ43A) from one battery board","Hot air, any phone or electronics repair shop. Nothing goes back in. Keep the second board untouched as a 36 V spare",1,10,"Estimate","Repair shop",""),
 ("Power","MIDI fuses 58 V: 50 A x2 + 60 A x1, + MIDI holder","Ordered 2026-11-18: fuses 5.20 + 2.60, holder 10.69. Fit 50 A; 60 A is a spare only, never the normal fuse. Right at the battery. Check the holder's stud size when it arrives",1,18.49,"Ordered","Local shop",""),
 ("Power","Battery isolator 275 A, ON-OFF (marked 32 V DC)","Ordered 2026-11-18. Rated 32 V DC: switch it only with the contactor open (motors off), never under load at 42 V. These usually have M10 (3/8 in) studs: measure on arrival",1,9.49,"Ordered","Local shop",""),
 ("Power","Shipping + taxes, isolator and MIDI order","Ordered 2026-11-18: shipping 11.50 + taxes 7.12",1,18.62,"Ordered","Local shop",""),
 ("Power","XT90-S anti-spark connector pairs","Pack output to the rover. In your stock",1,0,"Owned","",""),
 ("Power","INA228 current monitor module","85 V bus, firmware 2.2 detects it. Use with the external shunt (remove an onboard shunt if fitted)",1,7.78,"Ordered","AliExpress",""),
 ("Power","Shunt 50 A / 75 mV, FL-2","Ordered 2026-11-22 on Amazon.de. Right after the isolator; sense wires to the INA228",1,9.32,"Ordered","Amazon.de",""),
 ("Power","12 V converter, 20-60 V in, 12 V 20 A (240 W)","Ordered 2026-11-22 on Amazon.de. 4 wires: check the two blacks are connected (non-isolated). Remove any inline input fuse",1,18.45,"Ordered","Amazon.de",""),
 ("Power","DC contactor JWDAWN SW80-12 (Albright SW80 copy), 12 V coil, 125 A","Ordered 2026-11-22 on Amazon.de (seller Dawn EV). On arrival: coil 11-20 ohm (red lead on +), 30 min at 12 V stays touchable; else return before 15 Jan. Coil + to PDB J10 CONT +, - to GND (built-in diode). M8 studs",1,20.81,"Ordered","Amazon.de",""),
 ("Power","Contactor seller shipping","Ordered 2026-11-22 on Amazon.de",1,14.08,"Ordered","Amazon.de",""),
 ("Power","Main switch 1-0-2, 22 mm, 2 contacts (replaces the Pololu latch)","Wired to PDB J2 pin 1 and pin 3 (positions 1 and 2 both on); second contact optional for the firmware. Needs the 'manual switch' firmware change before use. Gold or silver contacts (only 0.5 mA)",1,8,"Estimate","Electrical wholesaler / AliExpress",""),
 ("Boards","Carrier board RCB-1 Rev 3: JLCPCB PCB + full assembly","Ordered 2026-11-09: 5 PCBs 9.27 + 2 assembled (Economic, incl. through-hole) 45.70",1,54.97,"Ordered","JLCPCB","https://jlcpcb.com"),
 ("Boards","Power board PDB-1 Rev 1: JLCPCB PCB + full assembly","Ordered 2026-11-09: 5 PCBs 9.35 + 2 assembled (Economic, incl. through-hole) 58.79",1,68.14,"Ordered","JLCPCB","https://jlcpcb.com"),
 ("Boards","Battery board BDB-1 Rev 1: JLCPCB PCB + full assembly","Ordered 2026-11-09: 5 PCBs 8.91 + 2 assembled (Economic, incl. through-hole) 34.58. Replaces the distribution block, the DIN fuse terminal, the precharge relay and resistor and the sense-lead fuse",1,43.49,"Ordered","JLCPCB","https://jlcpcb.com"),
 ("Boards","Littelfuse MINI 58 V fuses 7.5 A + 10 A (0997 series): not bought","For now BDB-1 F5 and the J3 inline holder use the two spare 15 A 58 V fuses from the LCSC order. Add the 7.5 A / 10 A to a later order with other parts, not on their own. Never fit 32 V blade fuses on the battery side",1,0,"Estimate","Later order",""),
 ("Wiring","Inline MINI fuse holder, 1.5 mm2 leads","J3 tap on the contactor's battery-side terminal, with a 10 A 58 V fuse",1,3,"Estimate","Auto parts / AliExpress",""),
 ("Boards","JLCPCB shipping, less coupons","Ordered 2026-11-09: shipping 37.78 - coupons 26.86. Order total 177.52 for all three boards",1,10.92,"Ordered","JLCPCB",""),
 ("Boards","Import VAT on the JLCPCB parcel, if the courier charges it","Order is over 150 EUR: 22 % Slovenian VAT + courier handling on delivery, unless it was prepaid at checkout. Delete this line if nothing is charged",1,45,"Estimate","Courier (DHL etc.)",""),
 ("Boards","LCSC order: JST housings and crimp terminals, IDC sockets, XT60-F x3, spare K7805, 58 V fuses 15 A x6 + 2 A x2","Ordered 2026-11-09, about 50 EUR so far (shipping and duty may still change). Combined with or shipped next to the JLCPCB order",1,50,"Ordered","LCSC","https://www.lcsc.com"),
 ("Boards","Mini blade fuse holders XFCN XF-508P-B-B (C19727305)","9 per power board, fitted by JLCPCB (Keystone 3568 clone, same footprint). Included in the power board price above",18,0,"Estimate","JLCPCB",""),
 ("Boards","Mini blade fuse assortment (ATM): 2, 5, 7.5 A","7.5 A x1, 5 A x5, 2 A x3, plus spares",1,6,"Estimate","Auto parts",""),
 ("Wiring","Hook-up wire 24 AWG and 22 AWG, 6 colours x 10 m each (HICTKON)","Ordered 2026-11-22 on Temu: 24 AWG 13.52 + 22 AWG 14.89. 24 AWG for JST XH/PH, 22 AWG for XH power pins and the VH sense lead",1,28.41,"Ordered","Temu",""),
 ("Wiring","Second 24 AWG 6-colour box, 60 m (HICTKON, 16-28 AWG kit)","Ordered 2026-11-22 on Temu. Duplicates the 24 AWG box above unless it was meant as another gauge",1,18.65,"Ordered","Temu",""),
 ("Wiring","Tool: SN ratchet crimper 58B Plus with 6 dies (incl. SN-2549 for JST)","Ordered 2026-11-22 on Temu. Tool, listed because it is money spent",1,12.74,"Ordered","Temu",""),
 ("Wiring","Flat ribbon cable 10-way, 1.27 mm, 28 AWG, 4 m","Ordered 2026-11-22 on Amazon.de. J4-J13 control cable with the LCSC IDC sockets, red stripe = pin 1",1,8.39,"Ordered","Amazon.de",""),
 ("Wiring","Copper lugs for 10 AWG: SC6-8 x10, SC6-5 x6 (+ SC6-10 x2 if the isolator has M10 studs)","M8: contactor, shunt, MIDI holder if M8. M5: BDB-1 J1/J2. Red/black heat shrink over each barrel. Crimp with a hex lug crimper",1,8,"Estimate","Temu / AliExpress",""),
 ("Panel","22 mm button: OFF / shutdown (red, flush, 1 NO)","Industrial style, e.g. Schneider XB5/XB7 or generic LA38/LAY5. The ON button is gone with the Pololu",1,4,"Estimate","Electrical wholesaler / AliExpress",""),
 ("Panel","22 mm selector switch, 3 positions, 2 NO","Mode: Standalone / RC (middle) / Pi",1,6,"Estimate","Electrical wholesaler / AliExpress",""),
 ("Panel","22 mm LED indicators, green + red, 6 V (or 5 V)","Powered from carrier J12-7 (5 V). Not 12 V or 24 V types",2,3,"Estimate","Electrical wholesaler / AliExpress",""),
 ("Panel","Panel plate 200 x 80 mm, 2-3 mm aluminium, drilled","Drilling drawing on the boards page; 22.3 mm step drill or punch",1,10,"Estimate","Local metal shop",""),
 ("Control","Waveshare ESP32-S3-ETH","Ordered from Waveshare 2026-11-16 (Yanwen UL718127434YP). Price is the earlier shop price: replace with the PayPal amount",1,16.95,"Ordered","Waveshare","https://www.waveshare.com"),
 ("Control","IMU MPU-6050 (GY-521), set of 3","Ordered 2026-11-22 on Amazon.de. Mount X forward, Y left, Z up. Two spares",1,8.19,"Ordered","Amazon.de",""),
 ("Control","NTC 10 k B3950 probes, waterproof, 5 pcs","Ordered 2026-11-22 on Amazon.de. Controllers L/R, battery, ambient + 1 spare. Check B value in ice water: ~33.6 k at 0 C",1,6.14,"Ordered","Amazon.de",""),
 ("Control","MCP23017 IO expansion board (Waveshare design, SpotPear)","Already ordered. Bench tests only (set address 0x20); the carrier has its own",1,11.2,"Ordered","AliExpress","https://a.aliexpress.com/_EwpekmS"),
 ("Panel","OLED 0.96 in 128 x 64, SSD1306, I2C (Hailege)","Ordered 2026-11-22 on Amazon.de. Address 0x3C (0x78 on the back). Wire J15 by the labels: some modules swap GND and VCC",1,8.19,"Ordered","Amazon.de",""),
 ("Panel","E-stop, 19 mm metal latching mushroom, 2NO + 2NC","Ordered 2026-11-22 on Temu. NC1 for the coil loop (PDB J3), NC2 for the ESP32 (carrier J7)",1,11.72,"Ordered","Temu",""),
 ("Wiring","Silicone wire 14 AWG (2.5 mm2), red + black","5 m each. BDB-1 to the 4 controllers (15 A fuses; the board terminals take 2.5 mm2 max)",1,10,"Estimate","AliExpress",""),
 ("Wiring","Silicone wire 10 AWG, red + black","2 m each. Main path: battery, fuse, isolator, shunt, contactor, BDB-1 studs (M5 ring lugs)",1,8,"Estimate","AliExpress",""),
 ("Wiring","4 mm bullet connector pairs","12 pairs for the motor phases. Check the motor leads first",1,4,"Estimate","AliExpress",""),
 ("DIN","Enclosure IP65 with DIN rail, 12-18 modules","Plastic distribution box (e.g. Merkur/Bauhaus). Mounts on the 2020 frame with M5 T-nuts",1,15,"Estimate","Hardware store",""),
 ("DIN","DIN terminal blocks 2.5 mm2, generic (UK-2.5B type)","12 V converter output, E-stop and sensor wires that leave the box. The boards have their own terminals for everything else",10,0.25,"Estimate","AliExpress / electrical shop",""),
 ("DIN","Terminal Schneider NSYTRV62, 6 mm2","Battery + and - where the 10 AWG cables enter the box",2,1.5,"Estimate","Electrical wholesaler",""),
 ("DIN","DIN end stops + jumper bridges, generic","End stop at both ends of every block; bridges for the bus terminals",1,4,"Estimate","AliExpress",""),
 ("DIN","DIN rail PCB mounting clips","Clips for the three boards (M3 holes)",1,6,"Estimate","AliExpress",""),
 ("Wiring","Threadlocker, cable ties, spiral wrap, heat shrink","",1,17,"Estimate","Hardware store / AliExpress",""),
]
P2 = [
 ("RC","FlySky FS-i6X + FS-iA6B receiver","10-channel transmitter",1,56,"Listing price","racer.lt","https://www.racer.lt/item/flysky-i6x-fs-i6x-2-4ghz-10ch-afhds-2a-rc-transmitter-with-x6b-ia6b-a8s-receiver-for-fpv-rc-drone-35454.html"),
 ("RC","Receiver mount and antenna tubes","",1,3,"Estimate","RC shop",""),
]
P3 = [
 ("Pi","Raspberry Pi 5, 4 GB","Offer price 147.13, regular 168.44. 8 GB costs 190.34",1,147.13,"Shop price","galaxus.de","https://www.galaxus.de/en/s1/product/raspberry-pi-new-5-4gb-development-boards-kits-38955609"),
 ("Pi","Pi 5 active cooler","",1,6,"Estimate","Pi reseller",""),
 ("Pi","microSD 64 GB, A2","",1,12,"Estimate","Any",""),
 ("Pi","5 V 5 A USB-C buck for the Pi","From the 12 V bus. Pi 5 needs a full 5 A",1,12,"Estimate","Electronics shop",""),
 ("LiDAR","5 V 1 A buck for the LiDAR","From the power board LIDAR output (12 V). Mini 12 V to 5 V module",1,4,"Estimate","AliExpress / local",""),
 ("Camera","Raspberry Pi Camera Module 3 Wide","120 degrees",1,42.94,"Shop price","galaxus.de","https://www.galaxus.de/en/s1/product/raspberry-pi-camera-module-3-wide-angle-120-development-board-accessories-24041966"),
 ("Camera","Pi 5 camera cable, 300 mm","22-pin to 15-pin",1,4,"Estimate","Pi reseller",""),
 ("LiDAR","LiDAR LDRobot LD19 (DFRobot kit)","12 m, 5 V, UART 230400. Only 1 in stock at check",1,130.90,"Shop price","eu.robotshop.com","https://eu.robotshop.com/products/dfrobot-dtof-ld19-laser-lidar-sensor-kit-12m"),
 ("Light","LED light bar 12 in, rated 9-32 V","From the 12 V bus",1,25,"Estimate","Auto parts / AliExpress",""),
 ("Network","Ethernet switch 5-port, 12 V DC","e.g. Netgear GS105 type",1,25,"Estimate","Any",""),
 ("LiDAR","LiDAR mast parts","",1,6,"Estimate","Hardware store",""),
]

STAGES = ["Committed (ordered or owned)","1 Now (rest of the board order)","2 When the boards arrive (bench test)","3 When you build the rover","4 Later phases"]
def stage(part, status, phase):
    if status in ("Ordered","Owned"): return STAGES[0]
    if phase > 1: return STAGES[4]
    now = ("Littelfuse MINI 58 V","Import VAT","Mini blade fuse holders")
    bench = ("Waveshare ESP32","Main switch 1-0-2","Flat ribbon","Mini blade fuse assortment","Hook-up wire","IMU MPU","OLED","12 V converter")
    if part.startswith(now): return STAGES[1]
    if part.startswith(bench): return STAGES[2]
    return STAGES[3]

wb = Workbook()
F = lambda **k: Font(name="Arial", **k)
thin = Side(style="thin", color="BFBFBF")
hdr = PatternFill("solid", fgColor="1B2430")
eur = '€#,##0.00;(€#,##0.00);"-"'
blue = F(color="0000FF")

SHEETROWS = []
def phase_sheet(name, title, rows, phase=1):
    ws = wb.create_sheet(name)
    ws["A1"] = title; ws["A1"].font = F(bold=True, size=13)
    ws["A2"] = "Status: Ordered / Owned = committed. Blue cells are inputs. 'Shop price' and 'Listing price' were checked on 2026-11-08; 'Estimate' is a typical price. Prices incl. VAT, before shipping."
    ws["A2"].font = F(italic=True, color="5B6674")
    heads = ["No.","Group","Part","Spec / notes","Qty","Unit (€)","Total (€)","Status","Shop","Link","When to buy"]
    for i,h in enumerate(heads,1):
        c = ws.cell(row=4, column=i, value=h); c.font = F(bold=True, color="FFFFFF"); c.fill = hdr
        c.alignment = Alignment(vertical="center")
    r = 5
    for n,(g,p,s,q,pr,st,shop,url) in enumerate(rows,1):
        vals = [n,g,p,s,q,pr,None,st,shop,"open" if url else ""]
        for i,v in enumerate(vals,1):
            c = ws.cell(row=r, column=i, value=v); c.font = F(); c.border = Border(bottom=thin)
            c.alignment = Alignment(vertical="top", wrap_text=i in (3,4))
        ws.cell(row=r, column=5).font = blue
        ws.cell(row=r, column=6).font = blue; ws.cell(row=r, column=6).number_format = eur
        ws.cell(row=r, column=7, value=f"=E{r}*F{r}").number_format = eur
        if st in ("Shop price","Listing price"): ws.cell(row=r, column=8).font = F(bold=True, color="3B6D11")
        if st in ("Owned","Ordered"): ws.cell(row=r, column=8).font = F(bold=True, color="185FA5")
        c = ws.cell(row=r, column=11, value=stage(p, st, phase)); c.font = F(bold=stage(p, st, phase).startswith(("1","2"))); c.border = Border(bottom=thin)
        if url:
            c = ws.cell(row=r, column=10); c.hyperlink = url; c.font = F(color="0563C1", underline="single")
        r += 1
    last = r - 1
    SHEETROWS.append((name, phase, 5, last))
    ws.cell(row=r+1, column=3, value="Subtotal").font = F(bold=True)
    c = ws.cell(row=r+1, column=7, value=f"=SUM(G5:G{last})"); c.number_format = eur; c.font = F(bold=True)
    for k,v in {"A":5,"B":11,"C":40,"D":52,"E":6,"F":10,"G":11,"H":12,"I":17,"J":8,"K":34}.items():
        ws.column_dimensions[k].width = v
    ws.freeze_panes = "C5"; ws.sheet_view.showGridLines = False
    ws.auto_filter.ref = f"A4:K{last}"
    return f"'{name}'!G{r+1}"

ws = wb.active; ws.title = "Summary"
refs = [phase_sheet("Phase 1","Phase 1: drivable rover with the full infrastructure (web UI control)",P1),
        phase_sheet("Phase 2","Phase 2: RC control",P2,2),
        phase_sheet("Phase 3","Phase 3: Raspberry Pi, camera, LiDAR, light bar, network",P3,3)]
wb.move_sheet("Summary", offset=-3)
ws["A1"] = "Rover cost by phase"; ws["A1"].font = F(bold=True, size=14)
ws["A2"] = "Excludes robot arm, plow, 4G router and tools. Totals update from the phase sheets."; ws["A2"].font = F(italic=True, color="5B6674")
for i,h in enumerate(["Phase","What you get","Parts (€)","Contingency (€)","Phase total (€)","Running total (€)"],1):
    c = ws.cell(row=4, column=i, value=h); c.font = F(bold=True, color="FFFFFF"); c.fill = hdr
ws["A12"] = "Contingency (shipping from several shops, spares)"; ws["A12"].font = F()
ws["C12"] = 0.15; ws["C12"].number_format = "0%"; ws["C12"].font = blue; ws["C12"].fill = PatternFill("solid", fgColor="FFFF00")
ws["C12"].comment = Comment("Shipping alone is several orders: Robbo, sigmanortec, motedis, AliExpress, exp-tech, electrical wholesaler, Digi-Key, galaxus, RobotShop.","Claude")
desc = ["Drivable rover, all infrastructure, web UI over Ethernet or the ESP32's Wi-Fi",
        "Drive with the FlySky transmitter",
        "Camera, remote access, LiDAR mapping, light bar"]
for i,(ref,d) in enumerate(zip(refs,desc)):
    r = 5+i
    ws.cell(row=r, column=1, value=f"Phase {i+1}").font = F(bold=True)
    ws.cell(row=r, column=2, value=d).font = F()
    ws.cell(row=r, column=3, value=f"={ref}").number_format = eur
    ws.cell(row=r, column=4, value=f"=C{r}*$C$12").number_format = eur
    ws.cell(row=r, column=5, value=f"=C{r}+D{r}").number_format = eur
    ws.cell(row=r, column=6, value=f"=E{r}" if i==0 else f"=F{r-1}+E{r}").number_format = eur
    for col in (3,4,5,6): ws.cell(row=r, column=col).font = F(color="008000") if col==3 else F()
ws["A9"] = "All phases"; ws["A9"].font = F(bold=True)
for col,f in ((3,"=SUM(C5:C7)"),(4,"=SUM(D5:D7)"),(5,"=SUM(E5:E7)")):
    c = ws.cell(row=9, column=col, value=f); c.number_format = eur; c.font = F(bold=True)
ws["A14"] = "Notes"; ws["A14"].font = F(bold=True)
notes = [
 "Battery: the owner's 48 V (13S) e-bike pack (G70). One battery board runs without D4; a proper 48 V board (D4 = SMCJ58A, JLCPCB C438117; precharge 2 x 27-33 ohm) can be re-ordered later for about 60-65 EUR. Everything else is rated for 54.6 V; the ZS-X11H (60 V) is the tightest. Earlier plan: 36 V (10S) pack. (Tattu 6S sold.) (firmware: cells 6, cell type 0).",
 "AliExpress: since 1 July 2026 parcels up to €150 pay €3 duty per item type. Only buy there what is clearly cheaper or not sold in the EU.",
 "Main switch: a 1-0-2 switch on PDB J2 replaces the Pololu latch (firmware 'manual switch' mode still to be added). Open the isolator when parked: the converter draws standby power.",
 "Nothing rated 40 V or less may sit on the battery side: a full 10S pack is 42 V. That includes blade fuses (32 V) and the INA226 (36 V).",
 "RON prices converted at about 4.97 RON per euro.",
 "The carrier (RCB-1) and power board (PDB-1) replace the MOSFET and high-side modules, the 5 V buck, the ADS1115 and MCP23017 modules, the level shifter, the protoboard, the resistor kit, Dupont wiring and the DIN fuse terminals for the 12 V side.",
 "The battery board (BDB-1) replaces the DIN distribution block, the 42 V fuse terminal, the precharge relay and resistor and the inline sense fuse. Its 4 controller fuses are 58 V MINI fuses (Littelfuse 0997).",
]
for i,n in enumerate(notes):
    c = ws.cell(row=15+i, column=1, value="• "+n); c.font = F(); c.alignment = Alignment(wrap_text=True, vertical="top")
    ws.merge_cells(start_row=15+i, start_column=1, end_row=15+i, end_column=6); ws.row_dimensions[15+i].height = 30
for k,v in {"A":12,"B":62,"C":14,"D":16,"E":16,"F":17}.items(): ws.column_dimensions[k].width = v
pr = 23
ws.cell(row=pr, column=1, value="Buying plan: what to spend, and when").font = F(bold=True, size=13)
ws.cell(row=pr+1, column=1, value="Sums the 'When to buy' column of the phase sheets. Buy only the next stage; nothing in a later stage is needed earlier.").font = F(italic=True, color="5B6674")
for i,h in enumerate(["Stage","What it covers","Parts (€)"],1):
    c = ws.cell(row=pr+2, column=i, value=h); c.font = F(bold=True, color="FFFFFF"); c.fill = hdr
covers = ["Everything already paid for or owned: JLCPCB (3 boards) and LCSC orders of 11-09, the ESP32-S3-ETH, the isolator and MIDI fuse order of 11-18, the Temu order of 11-22 (wire, E-stop, crimper) and the Amazon.de order of 11-22 (contactor, converter, shunt, OLED, IMU, NTC, ribbon)",
          "Import VAT on the JLCPCB parcel if the courier charges it, and the 7.5 A / 10 A 58 V fuses",
          "Main switch, fuses, IMU, OLED, 12 V converter, cable wire: everything to power up and test the boards on the bench (with a current-limited lab supply, 20-60 V)",
          "Frame, suspension, 36 V battery, power path, contactor, panel, E-stop, heavy wiring, DIN box",
          "Phase 2 (RC) and Phase 3 (Pi, camera, LiDAR, light bar, network)"]
for i,(stg,cv) in enumerate(zip(STAGES,covers)):
    r = pr+3+i
    ws.cell(row=r, column=1, value=stg).font = F(bold=i in (1,2))
    c = ws.cell(row=r, column=2, value=cv); c.font = F(); c.alignment = Alignment(wrap_text=True, vertical="top")
    f = "+".join(f"SUMIFS('{n}'!G:G,'{n}'!K:K,A{r})" for n in ("Phase 1","Phase 2","Phase 3"))
    c = ws.cell(row=r, column=3, value="="+f); c.number_format = eur; c.font = F(bold=i in (1,2))
    ws.row_dimensions[r].height = 30
ws.cell(row=pr+9, column=1, value="Total").font = F(bold=True)
c = ws.cell(row=pr+9, column=3, value=f"=SUM(C{pr+3}:C{pr+7})"); c.number_format = eur; c.font = F(bold=True)
ws.cell(row=pr+10, column=1, value="Prices before shipping; add the contingency above for shipping and spares. Tools are included only once bought (crimper).").font = F(italic=True, color="5B6674")


# ---------------------------------------------------------------- All parts: one table with filters, formulas pointing at the phase sheets
from openpyxl.worksheet.table import Table, TableStyleInfo
wa = wb.create_sheet("All parts")
heads = ["Phase","No.","Group","Part","Qty","Total (€)","Status","Ordered?","When to buy","Shop"]
src = {"No.":"A","Group":"B","Part":"C","Qty":"E","Total (€)":"G","Status":"H","When to buy":"K","Shop":"I"}
for i,h in enumerate(heads,1):
    c = wa.cell(row=1, column=i, value=h); c.font = F(bold=True)
r = 2
for (name, phase, r0, r1) in SHEETROWS:
    for sr in range(r0, r1+1):
        wa.cell(row=r, column=1, value=f"Phase {phase}")
        for i,h in enumerate(heads,1):
            if h in src:
                c = wa.cell(row=r, column=i, value=f"='{name}'!{src[h]}{sr}")
                if h == "Total (€)": c.number_format = eur
        wa.cell(row=r, column=8, value=f'=IF(OR(G{r}="Ordered",G{r}="Owned"),"Committed","Open")')
        for i in range(1, 11): wa.cell(row=r, column=i).font = F()
        r += 1
last_all = r - 1
tab = Table(displayName="AllParts", ref=f"A1:J{last_all}")
tab.tableStyleInfo = TableStyleInfo(name="TableStyleMedium2", showRowStripes=True)
wa.add_table(tab)
for k,v in {"A":9,"B":5,"C":11,"D":46,"E":6,"F":11,"G":12,"H":11,"I":34,"J":20}.items(): wa.column_dimensions[k].width = v
wa.freeze_panes = "A2"

# ---------------------------------------------------------------- Status summary (pivot-style, formulas, updates live)
wp = wb.create_sheet("By status")
wp["A1"] = "Cost by order status and phase"; wp["A1"].font = F(bold=True, size=13)
wp["A2"] = "Sums of 'All parts'. Updates automatically when prices or statuses change in the phase sheets. Sheet 'Pivot' has the same as a real pivot table."; wp["A2"].font = F(italic=True, color="5B6674")
cols = ["Phase 1","Phase 2","Phase 3"]
def block(r0, title, key_col, keys):
    for i,h in enumerate([title, "Items"] + cols + ["Total (€)"],1):
        c = wp.cell(row=r0, column=i, value=h); c.font = F(bold=True, color="FFFFFF"); c.fill = hdr
    for j,k in enumerate(keys):
        r = r0+1+j
        wp.cell(row=r, column=1, value=k).font = F(bold=k=="Committed")
        wp.cell(row=r, column=2, value=f"=COUNTIFS('All parts'!{key_col}:{key_col},A{r})").font = F()
        for ci,ph in enumerate(cols):
            c = wp.cell(row=r, column=3+ci, value=f"=SUMIFS('All parts'!F:F,'All parts'!{key_col}:{key_col},$A{r},'All parts'!A:A,\"{ph}\")"); c.number_format = eur; c.font = F()
        c = wp.cell(row=r, column=6, value=f"=SUM(C{r}:E{r})"); c.number_format = eur; c.font = F(bold=True)
    rt = r0+1+len(keys)
    wp.cell(row=rt, column=1, value="Total").font = F(bold=True)
    for col in "BCDEF":
        c = wp[f"{col}{rt}"]; c.value = f"=SUM({col}{r0+1}:{col}{rt-1})"; c.font = F(bold=True)
        if col != "B": c.number_format = eur
    return rt + 2
nr = block(4, "Ordered?", "H", ["Committed", "Open"])
nr = block(nr, "Status", "G", ["Ordered", "Owned", "Shop price", "Listing price", "Your find", "Estimate"])
block(nr, "When to buy", "I", STAGES)
for k,v in {"A":36,"B":8,"C":13,"D":13,"E":13,"F":14}.items(): wp.column_dimensions[k].width = v
wp.sheet_view.showGridLines = False
wb.move_sheet("By status", offset=-(len(wb.sheetnames)-2))

ws.sheet_view.showGridLines = False
wb.save("/home/claude/rover-bom-phased.xlsx")
