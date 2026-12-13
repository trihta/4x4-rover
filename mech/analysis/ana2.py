import trimesh, numpy as np
T = trimesh.load("/mnt/user-data/uploads/65684af6-TopClamp-af.obj", force='mesh'); T.merge_vertices()
B = trimesh.load("/mnt/user-data/uploads/53e78a47-Bottomclamp-af.obj", force='mesh'); B.merge_vertices()
def hz(m,z,name):
    s=m.section(plane_origin=[0,0,z],plane_normal=[0,0,1])
    p,tf=s.to_2D(to_2D=np.eye(4))
    for P in p.polygons_full:
        print(f"{name} z={z}: outer bounds {np.round(P.bounds,2)} area {P.area:.0f}")
        for i in P.interiors:
            from shapely.geometry import Polygon
            q=Polygon(i); b=q.bounds
            print(f"    hole centre ({(b[0]+b[2])/2:.2f},{(b[1]+b[3])/2:.2f}) size {b[2]-b[0]:.2f} x {b[3]-b[1]:.2f}")
for z in (-4,1,5,9):  hz(T,z,"TOP")
for z in (11,16,24): hz(B,z,"BOT")
