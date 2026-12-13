import cadquery as cq, json
# Coordinates: x along the side rail, y along the axle (0 = outer face of the rail, + = inboard),
# z up, z = 0 = underside of the frame. Axle centre at x=0, z=ZC (from the owner's wheel model).
ZC   = -14.65
R    = 8.15          # bore radius (16.3 printed)
FLAT = 5.65          # D flat from bore centre (axle 5.5 + 0.15)
OFF  = 0.3           # each mating face 0.3 from the bore centre
D0, D1 = 16.3, 57.0  # D section (axle flat 14.8..58.5, 1.5 mm free each end)
L    = 60.0          # clamp length along the axle
HW   = 22.5          # half width (45 wide)
TL   = 15.0          # lower half thickness below its mating face
BX   = 15.5          # bolt x
ROWS = (10.0, 52.0)  # bolt rows: under the rail slot (y=10) and inboard
EAR_Y0, EAR_Y1, EAR_T, EAR_H, EAR_BOLT = 30.0, 45.0, 6.0, 22.0, (37.5, 10.0)
BAR_T = 4.0

def box(x0,x1,y0,y1,z0,z1):
    return cq.Workplane("XY").box(x1-x0,y1-y0,z1-z0,centered=False).translate((x0,y0,z0))
def ycyl(r,y0,y1,x=0,z=ZC):
    return cq.Workplane("XZ").circle(r).extrude(-(y1-y0)).translate((x,y0,z))
def zcyl(r,z0,z1,x,y):
    return cq.Workplane("XY").circle(r).extrude(z1-z0).translate((x,y,z0))
def xcyl(r,x0,x1,y,z):
    return cq.Workplane("YZ").circle(r).extrude(x1-x0).translate((x0,y,z))

# bore cutter: round everywhere, D-shaped (flat on top) in the D section
bore = ycyl(R,-1,D0).union(ycyl(R,D1,L+1)).union(ycyl(R,D0,D1).intersect(box(-R-1,R+1,D0,D1,ZC-R-1,ZC+FLAT)))

# ---- upper half (frame side, carries the D)
up = box(-HW,HW,0,L,ZC+OFF,0)
for s in (-1,1):   # ears that bolt to the cross member's side slots
    x0 = 10.2 if s>0 else -10.2-EAR_T
    ear = box(x0,x0+EAR_T,EAR_Y0,EAR_Y1,-0.01,EAR_H)
    up = up.union(ear)
up = up.cut(bore)
for y in ROWS:
    for x in (-BX,BX):
        up = up.cut(zcyl(2.75,ZC-40,30,x,y))
up = up.cut(xcyl(2.75,-30,30,EAR_BOLT[0],EAR_BOLT[1]))
try:
    up = up.edges("|Z and (<X or >X)").chamfer(1.0)
except Exception: pass

# ---- lower half (round)
lo = box(-HW,HW,0,L,ZC-OFF-TL,ZC-OFF).cut(bore)
for y in ROWS:
    for x in (-BX,BX):
        lo = lo.cut(zcyl(2.75,ZC-40,30,x,y))
try:
    lo = lo.edges("|Z and (<X or >X)").chamfer(1.0)
except Exception: pass

# ---- clamp bars (4 mm alu/steel, one per bolt row, under the lower half)
zb1 = ZC-OFF-TL; zb0 = zb1-BAR_T
bars=[]
for y in ROWS:
    b = box(-HW,HW,y-6,y+6,zb0,zb1)
    for x in (-BX,BX): b = b.cut(zcyl(2.75,zb0-1,zb1+1,x,y))
    bars.append(b)

# ---- fasteners (simplified)
def hexnut(x,y,z0,h=5.0,af=8.0):
    return cq.Workplane("XY").polygon(6,af/0.866).extrude(h).translate((x,y,z0))
bolts=[]; nuts=[]; tnuts=[]
for y in ROWS:
    for x in (-BX,BX):
        top = 6.0 if y==ROWS[0] else 6.0
        bolts.append(zcyl(2.5,zb0,zb0+40,x,y).union(zcyl(4.25,zb0-5,zb0,x,y)))   # M5x40 socket head
        if y==ROWS[0]:
            tnuts.append(box(x-5,x+5,y-4,y+4,1.2,5.2))        # rotate-in T-nut in the rail's bottom slot
        else:
            nuts.append(hexnut(x,y,0.0))                       # nylock on top of the upper half
for s in (-1,1):
    xe = (10.2+EAR_T) if s>0 else (-10.2-EAR_T)
    head0 = xe if s>0 else xe-5
    bolts.append(xcyl(2.5,min(xe,s*5.0),max(xe,s*5.0),EAR_BOLT[0],EAR_BOLT[1]).union(
                 xcyl(4.25,xe,xe+5,EAR_BOLT[0],EAR_BOLT[1]) if s>0 else xcyl(4.25,xe-5,xe,EAR_BOLT[0],EAR_BOLT[1])))
    tx0 = 4.8 if s>0 else -8.8
    tnuts.append(box(tx0,tx0+4,EAR_BOLT[0]-4,EAR_BOLT[0]+4,EAR_BOLT[1]-5,EAR_BOLT[1]+5))

# ---- frame: 2040 side rail (along x) and 2040 cross member over the axle (along y), bottoms flush at z=0
def slot_x(y,z,face):   # slot running along x
    if face=='bottom': return box(-200,200,y-3.1,y+3.1,-0.1,6)
    if face=='top':    return box(-200,200,y-3.1,y+3.1,40-6,40.1)
def slot_y(x,z,face):
    if face=='bottom': return box(x-3.1,x+3.1,-200,400,-0.1,6)
    if face=='top':    return box(x-3.1,x+3.1,-200,400,40-6,40.1)
    if face=='xp':     return box(10-6,10.1,-200,400,z-3.1,z+3.1)
    if face=='xn':     return box(-10.1,-10+6,-200,400,z-3.1,z+3.1)
rail = box(-90,90,0,20,0,40)
for f in ('bottom','top'): rail = rail.cut(slot_x(10,0,f))
for z in (10,30):
    rail = rail.cut(box(-200,200,-0.1,6,z-3.1,z+3.1)).cut(box(-200,200,14,20.1,z-3.1,z+3.1))
cross = box(-10,10,20,170,0,40)
for f in ('bottom','top'): cross = cross.cut(slot_y(0,0,f))
for z in (10,30): cross = cross.cut(slot_y(0,z,'xp')).cut(slot_y(0,z,'xn'))

# ---- axle and hub motor (schematic): axle Ø16, flat 5.5 above centre from y=14.8 to 58.5, end at 61.7
axle = ycyl(8.0,-4.3,61.7).cut(box(-9,9,14.8,58.5,ZC+5.5,ZC+9))
motor = ycyl(90,-60,-4.3).cut(ycyl(70,-61,-3)).union(ycyl(72,-58,-6.3))

parts = {"upper_half":up,"lower_half":lo,"bar_outboard":bars[0],"bar_inboard":bars[1],
         "rail_2040":rail,"cross_member_2040":cross,"axle":axle,"hub_motor":motor}
for i,b in enumerate(bolts): parts["bolt%d"%i]=b
for i,n in enumerate(nuts): parts["nut%d"%i]=n
for i,t in enumerate(tnuts): parts["tnut%d"%i]=t

# checks
def ov(a,b):
    try: return a.intersect(b).val().Volume()
    except Exception: return 0.0
print("upper vs axle", round(ov(up,axle),3), " lower vs axle", round(ov(lo,axle),3))
print("upper vs rail", round(ov(up,rail),3), " upper vs cross", round(ov(up,cross),3))
print("lower vs bolts", round(sum(ov(lo,b) for b in bolts[:4]),3), " upper vs bolts", round(sum(ov(up,b) for b in bolts),3))
print("ears vs cross", round(ov(up,cross),3))
print("ground clearance under bolt heads %.1f mm" % (90-(ZC-(zb0-5))))
print("upper vol %.1f cm3, lower %.1f cm3" % (up.val().Volume()/1000, lo.val().Volume()/1000))
print("closed opening across D: %.2f (axle 13.5), across round: %.2f (axle 16.0)" % ((FLAT-OFF)+(R-OFF), 2*(R-OFF)))

cq.exporters.export(up,"clamp3-upper-half.step"); cq.exporters.export(lo,"clamp3-lower-half.step")
cq.exporters.export(bars[0],"clamp3-bar.step")
cq.exporters.export(up,"clamp3-upper-half.stl"); cq.exporters.export(lo,"clamp3-lower-half.stl")
asm = cq.Assembly()
col = {"upper_half":(0.93,0.55,0.25),"lower_half":(0.35,0.6,0.85),"rail_2040":(0.75,0.75,0.78),"cross_member_2040":(0.68,0.68,0.72),
       "axle":(0.4,0.4,0.42),"hub_motor":(0.2,0.2,0.22)}
for k,v in parts.items():
    c = col.get(k,(0.55,0.55,0.6) if k.startswith(("bolt","nut","tnut")) else (0.6,0.62,0.66))
    asm.add(v,name=k,color=cq.Color(*c))
asm.save("clamp3-assembly.step")
import os
os.makedirs("stl",exist_ok=True)
for k,v in parts.items():
    cq.exporters.export(v,"stl/%s.stl"%k,tolerance=0.05 if k not in ("hub_motor","rail_2040","cross_member_2040") else 0.3,angularTolerance=0.2)
print("done")
