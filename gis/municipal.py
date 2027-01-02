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
from shapely.affinity import translate, affine_transform
from functools import lru_cache
import town
import water as gis_water
from scipy.ndimage import minimum_filter
import rasterio
from rasterio.features import rasterize
from rasterio.transform import from_origin

folder = Path(__file__).resolve().parent/"processed"/(sys.argv[sys.argv.index("--tile")+1] if "--tile" in sys.argv else "alene-lane")
data = json.loads((folder/"town-local.json").read_text())
assert data["units"] == "cm" and data["axes"] == ["east","south"]
layers = {k:{int(i):shape(g) for i,g in v.items()} for k,v in data["layers"].items()}
h = (np.asarray(Image.open(folder/"AleneLane.png"),dtype=float)-32768)*100/128 + (town.elevation_base(folder)-100)*100
rng = np.random.default_rng(3045)
# Carved water beds: adding the stored depth back gives the lidar water surface.
depth_file = folder/"depth.npy"
water_grid = minimum_filter(h+np.load(depth_file).astype(float),size=5) if depth_file.exists() else h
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


def oriented(a,b,c,out):
    # Order a triangle so the importer's normal, cross(c-a,b-a), points along out.
    n = np.cross(c-a,b-a)
    return (a,c,b) if n@out<0 else (a,b,c)


def wall(u,v,inward,zs,thick,xyz,colors,color):
    # A parapet along a bridge edge: deck level zs at u and v, 90 cm tall, 110 cm of girder below.
    u2,v2 = u+inward*thick,v+inward*thick
    P = lambda p,z:np.array([p[0],p[1],z],dtype=float)
    out = np.array([-inward[0],-inward[1],0.])
    quads = [((P(u,zs[0]-110),P(v,zs[1]-110),P(v,zs[1]+90),P(u,zs[0]+90)),out),
             ((P(u2,zs[0]),P(v2,zs[1]),P(v2,zs[1]+90),P(u2,zs[0]+90)),-out),
             ((P(u,zs[0]+90),P(v,zs[1]+90),P(v2,zs[1]+90),P(u2,zs[0]+90)),np.array([0,0,1.]))]
    for (A,B,C,D),o in quads:
        for tri in ((A,B,C),(A,C,D)):
            xyz.append(oriented(*tri,o)); colors.append(color)


def box3(c,half,z0,z1,xyz,colors,color):
    # An upright box centred on c (cm): half-width half, from z0 to z1.
    x,y = c
    P = lambda i,j,z:np.array([x+i*half,y+j*half,z],dtype=float)
    faces = [((P(-1,-1,z0),P(1,-1,z0),P(1,-1,z1),P(-1,-1,z1)),(0,-1,0)),
             ((P(1,-1,z0),P(1,1,z0),P(1,1,z1),P(1,-1,z1)),(1,0,0)),
             ((P(1,1,z0),P(-1,1,z0),P(-1,1,z1),P(1,1,z1)),(0,1,0)),
             ((P(-1,1,z0),P(-1,-1,z0),P(-1,-1,z1),P(-1,1,z1)),(-1,0,0)),
             ((P(-1,-1,z1),P(1,-1,z1),P(1,1,z1),P(-1,1,z1)),(0,0,1))]
    for (A,B,C,D),o in faces:
        for tri in ((A,B,C),(A,C,D)):
            xyz.append(oriented(*tri,np.array(o,dtype=float))); colors.append(color)


def slab(poly,zline,lift,color,xyz,colors):
    # A raised sidewalk: top and a riser down every edge, following the deck height line.
    for piece in s.get_parts(poly):
        if piece.geom_type!="Polygon" or piece.area<2000: continue
        for tri in triangulate(piece):
            xyz.append(oriented(*[np.array([*p,zline(p)+lift]) for p in tri],np.array([0,0,1.]))); colors.append(color)
        for ring in [piece.exterior,*piece.interiors]:
            pts = np.array(ring.coords)
            for u,v in zip(pts,pts[1:]):
                d = v-u; n = np.linalg.norm(d)
                if n<20: continue
                left = np.array([-d[1],d[0]])/n
                mid = (u+v)/2
                out = -left if piece.contains(s.Point(*(mid+left*3))) else left
                A,B = np.array([*u,zline(u)]),np.array([*v,zline(v)])
                Q = (A,B,B+[0,0,lift],A+[0,0,lift])
                for tri in ((Q[0],Q[1],Q[2]),(Q[0],Q[2],Q[3])):
                    xyz.append(oriented(*tri,np.array([*out,0.]))); colors.append(color)


def water_surface(file,layers):
    """Flat lake and pond surfaces and sloping river and stream ribbons, a few triangles each."""
    box = s.box(-50400,-50400,50400,50400)
    levels = gis_water.pond_levels()
    taken = s.Polygon()
    made = 0
    for kind,lift in (("Pond",-3),("River",-3),("Stream",-3),("Brook",-8)):
        for key,poly in layers.get(kind,{}).items():
            if kind=="Brook": poly = poly.buffer(gis_water.BROOK_WIDTH*50,quad_segs=2)
            poly = poly.intersection(box).difference(taken)
            taken = taken.union(poly)
            for n,part in enumerate(s.get_parts(poly)):
                if part.geom_type!="Polygon" or part.area<20000: continue
                tris = triangulate(s.segmentize(part,2000))
                a,b,c = tris.transpose(1,0,2)
                u,v = b-a,c-a
                tris = tris[u[:,0]*v[:,1]-u[:,1]*v[:,0]<0]
                if not len(tris): continue
                if kind=="Pond" and key in levels: z = np.full(tris.shape[:2],(levels[key]-100)*100+lift)
                else: z = height(tris,water_grid)+lift
                batch(file,f"Water {kind[0]}{int(key)}-{n}",np.concatenate((tris,z[...,None]),axis=-1),(10,48,58),False)
                made += 1
    print("Water surfaces",made)


def bridges(file,origin):
    """Bridge decks: the lidar bare earth has no bridge, so build one between the road ends."""
    east,north = origin
    box = s.box(-50400,-50400,50400,50400)
    to_local = [100,0,0,-100,-east*100,north*100]
    found = []
    with rasterio.open(town.raw/"terrain-town.tif") as dem:
        def ground(p):
            # Metres, sampled from the untouched lidar at a local point in centimetres.
            value = next(dem.sample([(east+p[0]/100,north-p[1]/100)],masked=True))[0]
            return None if np.ma.is_masked(value) else float(value)
        for key,g in gis_water.shapes(135).items():
            local = affine_transform(g,to_local)
            if not local.intersects(box): continue
            for n,part in enumerate(s.get_parts(local)):
                if part.geom_type!="Polygon" or part.area<30*10000: continue
                rect = np.array(part.minimum_rotated_rectangle.exterior.coords)[:4]
                sides = np.diff(np.vstack((rect,rect[:1])),axis=0)
                axis = sides[np.linalg.norm(sides,axis=1).argmax()]
                length = np.linalg.norm(axis); axis = axis/length
                side = np.array([-axis[1],axis[0]])
                center = rect.mean(0)
                span = max((rect-center)@axis)
                ends = []
                for sign in (-1,1):
                    samples = [ground(center+axis*sign*(span+300)+side*o) for o in (-200,-100,0,100,200)]
                    samples = [v for v in samples if v is not None]
                    ends.append(np.median(samples) if samples else None)
                if None in ends: continue
                z0,z1 = [(e-100)*100+6 for e in ends]
                found.append((key,n,part,center,axis,span,z0,z1))
    deck = s.Polygon()
    for key,n,part,center,axis,span,z0,z1 in found:
        clipped = part.intersection(box)
        if clipped.is_empty: continue
        deck = deck.union(part)
        zline = lambda xy:z0+(z1-z0)*np.clip(((np.asarray(xy)-center)@axis+span)/(2*span),0,1)
        xyz,colors = [],[]
        for piece in s.get_parts(clipped):
            if piece.geom_type!="Polygon": continue
            for tri in triangulate(piece):
                top = [np.array([*p,zline(p)]) for p in tri]
                xyz.append(oriented(*top,np.array([0,0,1.]))); colors.append((9,10,11))
                under = [np.array([*p,zline(p)-110]) for p in tri]
                xyz.append(oriented(*under,np.array([0,0,-1.]))); colors.append((80,78,72))
            ring = np.array(piece.exterior.coords)
            ccw = s.LinearRing(ring).is_ccw
            for u,v in zip(ring,ring[1:]):
                d = v-u
                if np.linalg.norm(d)<50 or abs(d@axis)/np.linalg.norm(d)<.8: continue
                if max(abs(u).max(),abs(v).max())>=50399 and (abs(u)>=50399).any() and (abs(v)>=50399).any(): continue
                inward = np.array([-d[1],d[0]])/np.linalg.norm(d)
                if not ccw: inward = -inward
                zs = (zline(u),zline(v))
                wall(u,v,inward,zs,30,xyz,colors,(110,106,96))
        # Sidewalks along both edges and globe lamps on a wide, long deck like Main Street's.
        width = part.area/max(1,2*span)
        if width>=700 and span>=700:
            # Only a strip inside each long edge: never across the ends, where the road meets the deck.
            strips = []
            for piece in s.get_parts(clipped):
                if piece.geom_type!="Polygon": continue
                pts = np.array(piece.exterior.coords)
                for u,v in zip(pts,pts[1:]):
                    d = v-u; L = np.linalg.norm(d)
                    if L<500 or abs(d@axis)/L<.8: continue
                    a,b2 = u+d/L*60,v-d/L*60
                    strips.append(s.LineString([a,b2]).buffer(170,cap_style="flat").intersection(piece))
            walk = s.union_all(strips) if strips else s.Polygon()
            slab(walk,zline,15,(150,146,138),xyz,colors)
            for piece in s.get_parts(clipped):
                if piece.geom_type!="Polygon": continue
                ring = s.LinearRing(np.array(piece.exterior.coords)); ccw = ring.is_ccw
                pts = np.array(piece.exterior.coords)
                for u,v in zip(pts,pts[1:]):
                    d = v-u; L = np.linalg.norm(d)
                    if L<1500 or abs(d@axis)/L<.8: continue
                    inward = np.array([-d[1],d[0]])/L
                    if not ccw: inward = -inward
                    for t in np.arange(300,L-200,2500):
                        c = u+d/L*t+inward*45
                        z = zline(c)+15
                        box3(c,8,z,z+320,xyz,colors,(140,135,120))
                        box3(c,17,z+320,z+370,xyz,colors,(238,228,190))
        if xyz: batch(file,f"Bridge {int(key)}-{n}",np.array(xyz),np.array(colors),True)
    print("Bridge decks",len(found))
    return deck


def road_paint(file,roads,centers,skip=None):
    # Double yellow centre line and white edge lines, only where the road is wide enough for two lanes.
    if not roads: return
    road = s.union_all(list(roads.values()))
    if skip is not None and not skip.is_empty: road = road.difference(skip)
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
    deck = bridges(file,data["origin_26919"])
    hard = s.Polygon()
    for name,color in [("Road",(9,10,11)),("Driveway",(15,16,17)),("Parking",(14,16,18)),
                       ("GravelParking",(66,56,43)),("Unpaved",(65,47,30)),
                       ("Sidewalk",(107,102,91)),("Walkway",(84,81,75))]:
        if not layers.get(name): continue
        surface = s.union_all(list(layers[name].values()))
        if name in ("Sidewalk","Walkway"):
            surface = surface.buffer(75 if name=="Sidewalk" else 55,quad_segs=3).intersection(
                s.box(-50400,-50400,50400,50400)).difference(s.union_all(list(layers["Building"].values())))
        surface = surface.difference(hard).difference(deck)
        pavement(file,name,surface,color)
        hard = hard.union(surface)
        if name=="Parking" and 231 in layers[name]:
            from school_parking import markings
            for label,paint,color in markings(data["origin_26919"],surface.intersection(layers[name][231])):
                pavement(file,label,paint,color,True)
    road_paint(file,layers.get("Road",{}),layers.get("Centerline",{}),deck)
    water_surface(file,layers)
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
