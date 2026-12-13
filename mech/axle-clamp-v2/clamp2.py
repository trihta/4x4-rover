import cadquery as cq
# Coordinates: x across the block, y along the axle (0 = wheel-side face, flush with the rail's outer face, + = inboard),
# z up, z=0 = underside of the frame. Axle centre at z=-14.65.
W, ZC = 60.0, -14.65
def box(x0,x1,y0,y1,z0,z1):
    return cq.Workplane("XY").box(x1-x0,y1-y0,z1-z0,centered=False).translate((x0,y0,z0))
def vhole(d,x,y,z0,z1):
    return cq.Workplane("XY").circle(d/2).extrude(z1-z0).translate((x,y,z0))

# --- top block 60 x 57 x 20: rectangular slot from below, deeper where the axle is still round
top = box(-W/2,W/2, 0,57, -20,0)
top = top.cut(box(-8.05,8.05, -1,16, -21, ZC+8.2))     # round part: 0.2 clearance so the flat alone locates the axle
top = top.cut(box(-8.05,8.05, 16,58, -21, ZC+5.15))    # flat part: slot top = axle flat (5.15 above centre)
# --- bottom plate 60 x 60 x 12 with a shallow R8.1 groove (2 mm deep)
pz1 = ZC-6.0; pz0 = pz1-12.0
bot = box(-W/2,W/2, 0,60, pz0,pz1)
groove = cq.Workplane("XZ").circle(8.1).extrude(-62).translate((0,-1,pz1-2.0+8.1))
bot = bot.cut(groove)
for x in (-20,20):
    for part in ('top','bot'):
        pass
holes = [(6.6,10),(5.5,47)]
for d,y in holes:
    for x in (-20,20):
        top = top.cut(vhole(d,x,y,-25,5)); bot = bot.cut(vhole(d,x,y,pz0-5,pz1+5))
for e in [top,bot]:
    pass
top = top.edges("|Z and (<X or >X)").chamfer(1.0)
bot = bot.edges("|Z and (<X or >X)").chamfer(1.0)
cq.exporters.export(top,"rover-clamp-top-v2.step"); cq.exporters.export(bot,"rover-clamp-bottom-v2.step")
cq.exporters.export(top,"top.stl"); cq.exporters.export(bot,"bot.stl")

# --- axle (from your wheel model): Ø16, flat 5.15 above centre from y=14.8 to 58.5, end at 61.7
ax = cq.Workplane("XZ").circle(8.0).extrude(-66).translate((0,-4.3,ZC))
cutflat = box(-9,9, 14.8,58.5, ZC+5.15, ZC+9)
axle = ax.cut(cutflat)
def vol(a,b):
    try: return a.intersect(b).val().Volume()
    except Exception: return 0.0
print("top volume cm3 %.1f, bottom %.1f" % (top.val().Volume()/1000, bot.val().Volume()/1000))
print("overlap axle/top %.3f mm3, axle/bottom %.3f mm3" % (vol(axle,top), vol(axle,bot)))
# gaps
tb = top.val().BoundingBox(); bb = bot.val().BoundingBox()
print("top z %.2f..%.2f  bottom z %.2f..%.2f  gap between halves %.2f" % (tb.zmin,tb.zmax,bb.zmin,bb.zmax,tb.zmin-bb.zmax))
print("ground clearance under clamp: %.1f mm (wheel R90)" % (90 - (ZC-pz0)))
print("frame underside above ground: %.1f mm" % (90 - ZC))
