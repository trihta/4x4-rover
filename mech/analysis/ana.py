import trimesh, numpy as np
from shapely.geometry import LineString
T = trimesh.load("/mnt/user-data/uploads/65684af6-TopClamp-af.obj", force='mesh'); T.merge_vertices()
B = trimesh.load("/mnt/user-data/uploads/53e78a47-Bottomclamp-af.obj", force='mesh'); B.merge_vertices()
def sec(m, y):
    s = m.section(plane_origin=[0,y,0], plane_normal=[0,1,0])
    if s is None: return None
    p,_ = s.to_2D(to_2D=np.array([[1,0,0,0],[0,0,1,0],[0,-1,0,0],[0,0,0,1]]))  # x->X, z->Y
    return p
def vline(polys, x):
    ln = LineString([(x,-100),(x,100)])
    out=[]
    for P in polys:
        g = P.intersection(ln)
        for gg in (g.geoms if hasattr(g,'geoms') else [g]):
            if gg.is_empty: continue
            ys=[c[1] for c in gg.coords]; out.append((round(min(ys),2),round(max(ys),2)))
    return sorted(out)
for y in [281,285,290,296,300,305,310,316,320,327,330,335,340,345,350,355,357,359.5]:
    row=[]
    for name,m in (("T",T),("B",B)):
        p = sec(m,y)
        if p is None: row.append(f"{name}: none"); continue
        polys = p.polygons_full
        b = np.round(p.bounds,2)
        row.append(f"{name}: x {b[0][0]}..{b[1][0]} z {b[0][1]}..{b[1][1]} @x400 {vline(polys,400)} @x394 {vline(polys,394)}")
    print(y, " | ".join(row))
print("---- outside bore")
for y in [285,300,326.85,340,350,358]:
    for name,m in (("T",T),("B",B)):
        p=sec(m,y); P=p.polygons_full
        print(y,name,"x386",vline(P,386),"x414",vline(P,414),"x372",vline(P,372),"x393",vline(P,393))
# D extents: z at x=400 top half along y
ys=np.arange(298,348,0.25); last=None
for y in ys:
    p=sec(T,y); v=vline(p.polygons_full,400)
    z=v[0][1] if v else None
    flag = z is not None and z>3
    if flag!=last: print("y %.2f top-bore-top z %s"%(y,z)); last=flag
# z planes in top file
import collections
vz=collections.Counter(np.round(T.vertices[:,2],2)); print("top z levels", sorted(vz.items())[:20])
vzb=collections.Counter(np.round(B.vertices[:,2],2)); print("bottom z levels", sorted(vzb.items())[:20])
