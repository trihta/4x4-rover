import trimesh, numpy as np
from shapely.geometry import Polygon
T = trimesh.load("/mnt/user-data/uploads/3730e31a-TopClamp.obj", force='mesh'); T.merge_vertices()
B = trimesh.load("/mnt/user-data/uploads/d8330f33-BottomClamp.obj", force='mesh'); B.merge_vertices()
for n,m in (("TOP",T),("BOT",B)):
    print(n,"bounds",np.round(m.bounds,2),"watertight",m.is_watertight,"vol",round(m.volume))
def hz(m,z,name):
    s=m.section(plane_origin=[0,0,z],plane_normal=[0,0,1])
    if s is None: print(name,z,"none");return
    p,tf=s.to_2D(to_2D=np.eye(4))
    for P in p.polygons_full:
        print(f"{name} z={z}: outer {np.round(P.bounds,2)}")
        for i in P.interiors:
            b=Polygon(i).bounds
            print(f"    hole ({(b[0]+b[2])/2:.2f},{(b[1]+b[3])/2:.2f}) {b[2]-b[0]:.2f} x {b[3]-b[1]:.2f}")
def hy(m,y,name):
    s=m.section(plane_origin=[0,y,0],plane_normal=[0,1,0])
    if s is None: print(name,y,"none");return
    M=np.array([[1,0,0,0],[0,0,1,0],[0,1,0,0],[0,0,0,1]])
    p,tf=s.to_2D(to_2D=M)
    for P in p.polygons_full:
        print(f"{name} y={y}: outer x,z {np.round(P.bounds,2)}")
        for i in P.interiors:
            b=Polygon(i).bounds
            print(f"    hole x {b[0]:.2f}..{b[2]:.2f} z {b[1]:.2f}..{b[3]:.2f}")
zs=sorted(set(np.round(T.vertices[:,2],2))); print("TOP z levels",zs[:40])
for z in (-6,-4,-2,1,3,5,8,9.5): hz(T,z,"TOP")
for z in (8,11,14,16.5,19,22,24.5): hz(B,z,"BOT")
for y in (281,290,300,310,320,330,340,350,357): hy(T,y,"TOP"); hy(B,y,"BOT")
