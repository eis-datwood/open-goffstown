"""Check common landscape edges and a vehicle-width path from Alene to the school."""
from collections import deque
from rasterio.features import rasterize
from affine import Affine
import json
import struct
from pathlib import Path
import numpy as np
from PIL import Image
import shapely as s
from shapely.affinity import translate
from shapely.geometry import shape

root = Path(__file__).parent/"processed"
heights = {}
surfaces = []
campus = []
parking = []
buildings = set()
roofs = {}
lot_batches = []
paint_batches = set()
school_batches = {}

def check_meshes(folder,x,y):
    buf = (folder/"municipal.bin").read_bytes()
    pos = 0
    while pos<len(buf):
        label,count,collision = struct.unpack_from("<32sII",buf,pos)
        pos += 40
        name = label.rstrip(b"\0").decode()
        if name.startswith("Mountain View "):
            assert bool(collision)==(name!="Mountain View detail")
            school_batches.setdefault(name,set()).add((x,y))
            if name=="Mountain View brick":
                records = np.frombuffer(buf,dtype=[("xyz","<f4",(3,3)),("rgb","u1",4)],count=count,offset=pos)
                assert not np.any(np.all(np.isclose(records["xyz"][:,:,1]+y*100800,151200),axis=1))
        if name.startswith(("Stall paint ","Access paint ","Curb stripe ","Island edge ")):
            assert not collision
            paint_batches.add(name.rsplit(" ",1)[0])
        if name.startswith("Parking "):
            assert collision
            records = np.frombuffer(buf,dtype=[("xyz","<f4",(3,3)),("rgb","u1",4)],count=count,offset=pos)
            lot_batches.append(records["xyz"][:,:,:2]+[100800*x,100800*y])
        if name.startswith("Building "):
            records = np.frombuffer(buf,dtype=[("xyz","<f4",(3,3)),("rgb","u1",4)],count=count,offset=pos)
            points = records["xyz"][records["rgb"][:,0]==18].reshape(-1,3)
            for a,b,z in points:
                if abs(a)!=50400 and abs(b)!=50400: continue
                key = name,round(a+100800*x),round(b+100800*y)
                if key in roofs:
                    assert abs(roofs[key]-z)<1,(key,roofs[key],z)
                roofs[key] = z
        pos += 40*count

for line in ["0,0",*(root.parent/"tiles.csv").read_text().splitlines()]:
    x,y = map(int,line.split(","))
    folder = root/(f"Tile_{x}_{y}" if x or y else "alene-lane")
    check_meshes(folder,x,y)
    heights[x,y] = np.asarray(Image.open(folder/"AleneLane.png"))
    data = json.loads((folder/"town-local.json").read_text())
    assert data["origin_26919"]==[290820.5+x*1008,4768560.5-y*1008]
    layers = data["layers"]
    buildings.update(layers["Building"])
    for name in ["Road","Driveway","Parking","Building"]:
        for key,g in layers.get(name,{}).items():
            if name=="Building" and key!="2947": continue
            dest = campus if name=="Building" else surfaces
            dest.append(translate(shape(g),x*100800,y*100800))
            if name=="Parking" and key=="231": parking.append(dest[-1])
edges = 0
for (x,y),h in heights.items():
    if (x+1,y) in heights:
        np.testing.assert_array_equal(h[:,-1],heights[x+1,y][:,0])
        edges += 1
    if (x,y+1) in heights:
        np.testing.assert_array_equal(h[-1,:],heights[x,y+1][0,:])
        edges += 1
print(edges,"matched edges,",len(buildings),"distinct buildings")
for kind in ("brick","roof","detail"):
    assert school_batches["Mountain View "+kind]=={(1,1),(1,2)}
school = s.union_all(campus,grid_size=1)
assert len(campus)==2 and school.geom_type=="Polygon"
routes = s.get_parts(s.union_all(surfaces,grid_size=1).buffer(-125))
start = s.Point(7100,4500)
route = min(routes,key=start.distance)
print("Pavement from start",start.distance(route)/100,"m, from school",school.distance(route)/100,"m")
assert start.distance(route)<2000 and school.distance(route)<3000

# Sample a connected vehicle-width path on a metre grid for GoffTestSchool.

mask = rasterize([route],out_shape=(3024,3024),transform=Affine(100,0,-50450,0,100,-50450))
seed = (575,549)
assert mask[seed[1],seed[0]]
lot = s.union_all(parking,grid_size=1)
assert lot.geom_type=="Polygon" and len(lot.interiors)==3
assert 5470<lot.area/10000<5490
assert paint_batches=={"Stall paint","Access paint","Curb stripe","Island edge"}
triangles = np.concatenate(lot_batches)
centers = triangles.mean(axis=1)
inside = s.contains_xy(lot,*centers.T)
area = s.area(s.polygons(triangles[inside])).sum()
assert abs(area/lot.area-1)<.001
for ring in lot.interiors:
    assert not s.contains_xy(s.Polygon(ring).buffer(-1),*centers.T).any()
print("Main parking mesh",round(area/10000),"square metres, three open islands")
end = s.Point(139000,157000)
assert lot.contains(end) and route.contains(end), "Main parking aisle unreachable"
target = (round(end.x/100)+504,round(end.y/100)+504)
parent = {seed:None}
queue = deque([seed])
while queue:
    x,y = queue.popleft()
    if (x-target[0])**2+(y-target[1])**2<=4:
        break
    for dx,dy in [(1,1),(1,0),(0,1),(-1,1),(1,-1),(-1,0),(0,-1),(-1,-1)]:
        nxt = x+dx,y+dy
        if nxt not in parent and 0<=nxt[0]<3024 and 0<=nxt[1]<3024 and mask[nxt[1],nxt[0]]:
            parent[nxt] = (x,y)
            queue.append(nxt)
else:
    raise ValueError("No route to campus")
path = []
point = (x,y)
while point:
    path.append(point)
    point = parent[point]
xy = (np.asarray(path[::-1])-504)*100
np.savetxt(root/"school-route.csv",xy,fmt="%d",delimiter=",")
print(len(path),"route samples",xy[0],xy[-1])
