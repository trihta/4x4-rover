import trimesh, numpy as np
from shapely.geometry import Polygon, LineString
T = trimesh.load("/mnt/user-data/uploads/df407dcf-TopClamp.obj", force='mesh'); T.merge_vertices()
B = trimesh.load("/mnt/user-data/uploads/fc69efd2-BottomClamp.obj", force='mesh'); B.merge_vertices()
for n,m in (("TOP",T),("BOT",B)): print(n,"bounds",np.round(m.bounds,2),"wt",m.is_watertight)
def holes(m,z):
    s=m.section(plane_origin=[0,0,z],plane_normal=[0,0,1])
    if s is None: return None
    p,_=s.to_2D(to_2D=np.eye(4)); out=[]
    for P in p.polygons_full:
        for i in P.interiors:
            b=Polygon(i).bounds; out.append((round((b[0]+b[2])/2,2),round((b[1]+b[3])/2,2),round(b[2]-b[0],2),round(b[3]-b[1],2)))
    return sorted(out,key=lambda h:(h[1],h[0]))
for z in (-4.5,-1,1,3,3.5,4,5.6,6,8,9.5): print("TOP z",z,holes(T,z))
for z in (10.6,12,15,18,18.6,20,24.8): print("BOT z",z,holes(B,z))
