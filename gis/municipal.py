"""Generate local-only mesh batches in Unreal centimeters from town.py output."""
from pathlib import Path
import csv
import json
import struct
import sys
import numpy as np
from PIL import Image
import shapely as s
from shapely.geometry import shape
from shapely.affinity import translate
from functools import lru_cache
import town
from rasterio.features import rasterize
from rasterio.transform import from_origin

folder = Path(__file__).resolve().parent/"processed"/(sys.argv[sys.argv.index("--tile")+1] if "--tile" in sys.argv else "alene-lane")
data = json.loads((folder/"town-local.json").read_text())
assert data["units"] == "cm" and data["axes"] == ["east","south"]
layers = {k:{int(i):shape(g) for i,g in v.items()} for k,v in data["layers"].items()}
h = (np.asarray(Image.open(folder/"AleneLane.png"),dtype=float)-32768)*100/128 + (town.elevation_base(folder)-100)*100
rng = np.random.default_rng(3045)
# Street addresses by town building id. Unlisted buildings keep "Building <id>".
addresses = {int(r["building_id"]):r["address"]
             for r in csv.DictReader((Path(__file__).parent/"addresses.csv").open(encoding="utf-8"))}


def height(xy,h=h):
    x,y = np.moveaxis(xy/100+504,-1,0)
    i,j = np.minimum(x.astype(int),1007),np.minimum(y.astype(int),1007)
    a,b = x-i,y-j
    return ((1-b)*((1-a)*h[j,i]+a*h[j,i+1])+b*((1-a)*h[j+1,i]+a*h[j+1,i+1]))


def triangulate(polygons):
    pieces = s.get_parts(s.constrained_delaunay_triangles(polygons))
    return s.get_coordinates(s.orient_polygons(pieces,exterior_cw=True)).reshape(-1,4,2)[:,:3]


def batch(file,label,xyz,colors,collision=True):
    # One record per triangle, clockwise outside, linear RGB bytes.
    xyz = np.asarray(xyz,dtype="<f4")
    assert np.isfinite(xyz).all() and len(label)<32
    area = np.linalg.norm(np.cross(xyz[:,1]-xyz[:,0],xyz[:,2]-xyz[:,0]),axis=1)
    triangles = np.empty(len(xyz),dtype=[("xyz","<f4",(3,3)),("rgba","u1",4)])
    triangles["xyz"] = xyz
    triangles["rgba"][:,:3] = colors
    triangles["rgba"][:,3] = 255
    triangles = triangles[area>0.001]
    if len(triangles):
        file.write(struct.pack("<32sII",label.encode(),len(triangles),collision))
        file.write(triangles.tobytes())


@lru_cache(maxsize=8)
def neighbor(x,y):
    path = folder.parent/(f"Tile_{x}_{y}" if x or y else "alene-lane")
    data = json.loads((path/"town-local.json").read_text())["layers"]
    dem = (np.asarray(Image.open(path/"AleneLane.png"),dtype=float)-32768)*100/128 + (town.elevation_base(path)-100)*100
    return data,dem


cells = {(0,0),*(tuple(map(int,line.split(","))) for line in
         (Path(__file__).parent/"tiles.csv").read_text().splitlines())}


def roof_frame(kind,key,p):
    # All pieces use the same oriented rectangle and grade in world space.
    # Continue the existing pilot roof where that level already owns a piece.
    if "--tile" not in sys.argv or max(map(abs,p.bounds))<50400:
        return np.array(p.minimum_rotated_rectangle.exterior.coords),height(s.get_coordinates(p)),[]
    x,y = map(int,folder.name.split("_")[1:])
    parts,grades,shared = [],[],[]
    pilot = None
    for i,j in sorted(cells):
        if abs(i-x)>1 or abs(j-y)>1: continue
        layers,dem = neighbor(i,j)
        g = layers[kind].get(str(key))
        if not g: continue
        piece = shape(g)
        if (i,j)==(0,0): pilot = piece
        parts.append(translate(piece,i*100800,j*100800))
        grades.append(height(s.get_coordinates(piece),dem))
        if (i,j)!=(x,y): shared.append(((i-x)*50400,(j-y)*50400))
    outline = s.union_all(parts)
    if pilot is not None:
        outline = pilot
        grades = [height(s.get_coordinates(pilot),neighbor(0,0)[1])]
    rect = np.array(outline.minimum_rotated_rectangle.exterior.coords)
    return rect-[x*100800,y*100800],np.concatenate(grades),shared


def structure(file,kind,key,p):
    if kind=="Building" and key==2947:
        from school import build
        return build(file,folder,data["origin_26919"],p,batch,triangulate)
    # Split the actual footprint on its longest oriented axis for a gable.
    rect,grade,shared = roof_frame(kind,key,p)
    sides = np.diff(rect,axis=0)
    axis = sides[np.linalg.norm(sides,axis=1).argmax()]
    axis /= np.linalg.norm(axis)
    normal = np.array([-axis[1],axis[0]])
    center = rect[:4].mean(0)
    half = max((rect-center)@normal)
    deck = kind=="Deck"
    wall = {"Deck":85,"Building":365,"Outbuilding":235}[kind]
    base = min(grade.min(),height(s.get_coordinates(p)).min())-100
    eave = np.median(grade)+wall
    tint = [(118,112,96),(87,102,115),(145,131,103),(108,119,112)][key%4]
    xyz,colors = [],[]
    for sign in (1,-1):
        a,b = center-axis*200000,center+axis*200000
        offset = sign*normal*200000
        side = p.intersection(s.Polygon([a,b,b+offset,a+offset]))
        roof = triangulate(side)
        def top(coords):
            rise = np.maximum(0,half-np.abs((coords-center)@normal))*(0 if deck else .5)
            return np.concatenate((coords,(rise+eave)[...,None]),axis=-1)
        xyz.extend(top(roof))
        colors.extend([(83,52,32) if deck else (18,21,23)]*len(roof))
        for part in s.get_parts(s.orient_polygons(side)):
            if part.geom_type!="Polygon": continue
            for ring in [part.exterior,*part.interiors]:
                points = top(np.array(ring.coords))
                for u,v in zip(points,points[1:]):
                    if max(abs((u[:2]-center)@normal),abs((v[:2]-center)@normal))<.001: continue
                    if any((dx and u[0]==v[0]==dx) or (dy and u[1]==v[1]==dy)
                           for dx,dy in shared): continue
                    lo,hi = [*u[:2],base],[*v[:2],base]
                    xyz.extend([[lo,u,v],[lo,v,hi]])
                    colors.extend([(64,41,25) if deck else tint]*2)
    name = addresses.get(key) if kind=="Building" else None
    batch(file,name or f"{kind} {key}",xyz,colors)


def pavement(file,kind,polygon,color,paint=False):
    if polygon.is_empty: return
    # Intersect 1 m terrain cells with the outline to retain the measured edge.
    j,i = np.nonzero(rasterize([(polygon,1)],out_shape=(1008,1008),
        transform=from_origin(-50400,50400,100,100),all_touched=True))
    x,y = i*100-50400,50300-j*100
    cells = s.box(x,y,x+100,y+100)
    parts = s.get_parts(s.intersection(cells,polygon))
    tris = triangulate(parts[s.area(parts)>0])
    assert abs(s.area(s.polygons(tris)).sum()-polygon.area)<max(1,polygon.area*(.02 if paint else 2e-6))
    # Merge sub-centimeter slivers at cell boundaries before Chaos cooks collision.
    tris = np.round(tris)
    a,b,c = tris.transpose(1,0,2)
    u,v = b-a,c-a
    tris = tris[u[:,0]*v[:,1]-u[:,1]*v[:,0]<0]
    if not paint: assert abs(s.area(s.polygons(tris)).sum()-polygon.area)<max(1000,polygon.area*.003)
    vertices = np.concatenate((tris,(height(tris)+(7 if paint else 5))[...,None]),axis=-1)
    for tile,indices in tiles(tris.mean(axis=1)):
        batch(file,f"{kind} {tile}",vertices[indices],color,not paint)
    print(kind,len(tris),round(polygon.area/10000),"square meters")


def tiles(xy):
    # Bound shadow and visibility work to 126 m squares.
    ids = np.floor((xy+50400)/12600).astype(int)
    keys = ids[:,0]*9+ids[:,1]
    for key in np.unique(keys):
        yield key,np.flatnonzero(keys==key)


def woodland(file,blocked):
    # Keep town points separate from deterministic infill on mapped woodland.
    cover = s.union_all(list(layers["Vegetation"].values()))
    s.prepare(cover)
    mask = blocked.buffer(280)
    s.prepare(mask)
    mapped = np.array([p.coords[0] for p in layers["Tree"].values()]).reshape(-1,2)
    clear = lambda pts: pts[~s.contains_xy(mask,*pts.T)]
    mapped = clear(mapped)
    grid = np.mgrid[-49600:49600:1250,-49600:49600:1250].reshape(2,-1).T
    grid = clear(grid+rng.uniform(-315,315,grid.shape))
    grid = grid[s.contains_xy(cover,*grid.T)]
    if len(mapped):
        grid = grid[np.min(np.linalg.norm(grid[:,None]-mapped,axis=2),axis=1)>550]
    print("Mapped trees",len(mapped),"woodland infill",len(grid))
    if "--tile" in sys.argv:
        # Store compact placements. The runtime uses one instanced component per species.
        pts = np.concatenate((mapped,grid))
        count = len(pts)
        records = np.column_stack((pts,height(pts)-15,rng.uniform(950,1700,count),
                                   rng.uniform(0,360,count),rng.choice(3,count,p=[.35,.25,.4])))
        if "Tile_1_2" == folder.name and 2947 in layers["Building"]:
            # Small deciduous trees on the entrance island and classroom lawn.
            lawn = np.array([[-26.4,5.0],[-31,6.4],[-10.0,26],[-12.7,39],
                             [-15.6,54],[-18.6,69]])*100+[44200,-50600]
            lawn = lawn[~s.contains_xy(blocked.buffer(125),*lawn.T)]
            for j,(x,y) in enumerate(lawn):
                if np.any(np.linalg.norm(records[:,:2]-[x,y],axis=1)<400): continue
                z = height(np.array([x,y]))
                records = np.vstack((records,[x,y,z-10,470+60*(j%3),j*137%360,2]))
            print("School trees",len(records)-count)
        dest = Path(__file__).resolve().parents[1]/"src/OpenGoffstown/Content/OpenGoffstown/LocalGIS/Trees"
        dest.mkdir(parents=True,exist_ok=True)
        records.astype("<f4").tofile(dest/(folder.name+".bin"))
        return
    for label,pts in [("Town trees",mapped),("Woodland",grid)]:
        for start,indices in tiles(pts):
            xy = pts[indices]
            z = height(xy)
            size = rng.uniform(950,1700,len(xy))
            evergreen = rng.random(len(xy))<.32
            tint = np.where(evergreen[:,None],[6,25,12],[22,46,9])*rng.uniform(.7,1.3,(len(xy),1))
            theta = np.arange(7)*2*np.pi/7
            rays = np.stack((np.cos(theta),np.sin(theta)),axis=1)
            def ring(level,radius):
                r = np.broadcast_to(radius,size.shape)*size
                pos = xy[:,None,:]+r[:,None,None]*rays
                return np.dstack((pos,np.repeat((z+level*size)[:,None],7,axis=1)))
            rings = [ring(-.08,.015),ring(.42,.011),ring(.27,.09),
                     ring(.45,np.where(evergreen,.22,.27)),ring(.75,np.where(evergreen,.11,.29)),
                     ring(.94,np.where(evergreen,.035,.17)),ring(1,0)]
            tris,colors = [],[]
            for k,(lower,upper) in enumerate(zip(rings,rings[1:])):
                for a,b,c in [(lower,upper,np.roll(upper,-1,1)),(lower,np.roll(upper,-1,1),np.roll(lower,-1,1))]:
                    tris.append(np.stack([a,b,c],axis=2).reshape(-1,3,3))
                    color = np.full_like(tint,[29,17,9]) if k==0 else tint*(.58+.11*k)
                    colors.append(np.repeat(color,7,axis=0))
            batch(file,f"{label} {start}",np.concatenate(tris),np.concatenate(colors),False)


def road_paint(file,roads,centers):
    # Double yellow centre line and white edge lines, only where the road is wide enough for two lanes.
    if not roads: return
    road = s.union_all(list(roads.values()))
    box = s.box(-50400,-50400,50400,50400)
    wide = road.buffer(-270)
    if wide.is_empty: return
    if centers:
        mid = s.union_all(list(centers.values())).intersection(wide)
        if not mid.is_empty:
            yellow = mid.buffer(15,cap_style="flat").difference(mid.buffer(5,cap_style="flat"))
            pavement(file,"Centre line",yellow.intersection(box),(192,144,38),True)
    edge = road.buffer(-25).difference(road.buffer(-40)).intersection(wide.buffer(320)).intersection(box)
    pavement(file,"Edge line",edge,(195,193,173),True)


with (folder/"municipal.bin").open("wb") as file:
    hard = s.Polygon()
    for name,color in [("Road",(9,10,11)),("Driveway",(15,16,17)),("Parking",(14,16,18)),
                       ("GravelParking",(66,56,43)),("Unpaved",(65,47,30)),
                       ("Sidewalk",(107,102,91)),("Walkway",(84,81,75))]:
        if not layers.get(name): continue
        surface = s.union_all(list(layers[name].values()))
        if name in ("Sidewalk","Walkway"):
            surface = surface.buffer(75 if name=="Sidewalk" else 55,quad_segs=3).intersection(
                s.box(-50400,-50400,50400,50400)).difference(s.union_all(list(layers["Building"].values())))
        surface = surface.difference(hard)
        pavement(file,name,surface,color)
        hard = hard.union(surface)
        if name=="Parking" and 231 in layers[name]:
            from school_parking import markings
            for label,paint,color in markings(data["origin_26919"],surface.intersection(layers[name][231])):
                pavement(file,label,paint,color,True)
    road_paint(file,layers.get("Road",{}),layers.get("Centerline",{}))
    bands = [(hard.buffer(r),r/100) for r in (250,200,150,100,50,0)]
    edge = rasterize(bands,out_shape=(2017,2017),fill=6,dtype="float32",
                     transform=from_origin(-50425,50425,50,50))[::-1]
    np.save(folder/"town-edge.npy",edge)
    obstacles = [hard]
    for kind in ("Building","Deck","Outbuilding"):
        for key,p in layers[kind].items():
            structure(file,kind,key,p)
            obstacles.append(p)
    woodland(file,s.union_all(obstacles))
