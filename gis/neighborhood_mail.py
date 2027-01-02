"""Generate local mailbox tables from mapped buildings, site numbers and pavement."""
import json
from collections import defaultdict
from pathlib import Path
from urllib.parse import urlencode
from urllib.request import urlopen

import numpy as np
import shapely as s
from shapely.geometry import shape
from shapely.affinity import affine_transform
import town

root = Path(__file__).resolve().parent
cells = [(0,0)]+[tuple(map(int,row.split(","))) for row in (root/"tiles.csv").read_text().splitlines()]
base = town.base.split("Planimetric_")[0]
def query(service,fields):
    # Include a buffer for parcels and street approaches across level edges.
    x,y = zip(*cells)
    bounds = [town.east+1008*min(x)-604,town.north-1008*max(y)-604,
              town.east+1008*max(x)+604,town.north-1008*min(y)+604]
    cache = town.raw/("mail-"+service.split('/')[0]+"-"+"-".join(map(str,bounds))+".json")
    if not cache.exists():
        found, offset = [], 0
        while True:
            params = urlencode(dict(f="json",geometryType="esriGeometryEnvelope",inSR=26919,outSR=26919,
                geometry=",".join(map(str,bounds)),outFields=fields,returnGeometry="true",
                orderByFields="OBJECTID",resultOffset=offset,resultRecordCount=1000))
            result = json.load(urlopen(base+service+"/query?"+params,timeout=120))
            if "error" in result:
                raise ValueError(result["error"])
            found += result["features"]
            offset += len(result["features"])
            if not result["features"] or not result.get("exceededTransferLimit"): break
        cache.write_text(json.dumps(dict(features=found)))
    return json.loads(cache.read_text())["features"]

parcels = query("Parcels_MassGIS_view/FeatureServer/1","D_GIS_ADDR_NUM,D_GIS_FULL_STR,UseCodeDesc")
streets = query("Planimetric_Data_For_App_Feature_Layer_view/FeatureServer/150","Street_Name")

def geometry(feature):
    g=feature["geometry"]
    if "paths" in g:
        geom=s.MultiLineString(g["paths"])
    else:
        geom=s.Polygon()
        for ring in g["rings"]:
            geom=geom.symmetric_difference(s.make_valid(s.Polygon(ring)))
    return affine_transform(geom,[1,0,0,-1,-town.east,town.north])

layers=defaultdict(lambda:defaultdict(list))
for x,y in cells:
    path = root/"processed"/(f"Tile_{x}_{y}" if x or y else "alene-lane")
    data=json.loads((path/"town-local.json").read_text())
    for kind,features in data["layers"].items():
        if kind in ("Tree","Vegetation"): continue
        for key,g in features.items():
            layers[kind][key].append(affine_transform(shape(g),[.01,0,0,.01,x*1008,y*1008]))
def merged(kind):
    return {k:s.union_all(gs,grid_size=.001) for k,gs in layers[kind].items()}
buildings=merged("Building")
lots=[geometry(f) for f in parcels]
index=s.STRtree(lots)
def info(i):
    a=parcels[i]["attributes"]
    return (a["D_GIS_ADDR_NUM"] or "").strip(), (a["D_GIS_FULL_STR"] or "").strip(),a["UseCodeDesc"]

def street_key(name):
    return name.replace(" ","").upper()

def generate():
    import re, math
    from shapely.ops import nearest_points
    from PIL import Image
    lines=defaultdict(list)
    names={}
    for feature in streets:
        name=feature["attributes"]["Street_Name"]
        if name:
            names[street_key(name.rsplit(" ",1)[0])]=name.title()
            lines[street_key(name.rsplit(" ",1)[0])].append(geometry(feature))
    lines={k:s.union_all(v) for k,v in lines.items()}
    residential={"Single Family","Single Fam MDL-01","SFR w/Acc Dwl Unit","TWO FAMILY",
                 "THREE FAM","PRI RES MDL-01","CONDO mdl 01","Condominium","Manufactured Home","SFR WATER"}
    homes=defaultdict(list)
    skipped=[]
    for key,g in buildings.items():
        for i in index.query(g.centroid,predicate="within"):
            num,street,kind=info(i)
            if kind not in residential or street=="ALENE": continue
            num=re.sub(r"^(\d+) ([A-Za-z])$",r"\1\2",num)
            if not re.fullmatch(r"\d+[A-Za-z]?(?: A[&/]B)?",num):
                skipped.append(info(i)); continue
            for n in ([num.split()[0]+suffix for suffix in "AB"] if " " in num else [num.upper()]):
                homes[street_key(street),n].append((i,g))

    road=s.union_all(list(merged("Road").values()),grid_size=.01)
    drives=list(merged("Driveway").values())+list(merged("Unpaved").values())
    obstacles=drives+list(buildings.values())+list(merged("Outbuilding").values())+list(merged("Parking").values())
    obstacles.extend(g.buffer(.8) for k in ("Sidewalk","Walkway") for g in merged(k).values())
    obstacles.extend(g.buffer(1.5) for k in ("River","Stream","Pond","Brook") for g in merged(k).values())
    for x,y in cells[1:]:
        trees=root.parent/"src/OpenGoffstown/Content/OpenGoffstown/LocalGIS/Trees"/f"Tile_{x}_{y}.bin"
        xy=np.fromfile(trees,dtype="<f4").reshape(-1,6)[:,:2]/100
        obstacles.extend(s.points(xy+[x*1008,y*1008]))
    source=root.parent/"src/OpenGoffstown/Source/OpenGoffstown"
    for file,first in [("Trees.inc",0),("Poles.inc",1)]:
        for row in (source/file).read_text().splitlines():
            if row.startswith("{"):
                coords=row[1:].split(",")
                obstacles.append(s.Point(int(coords[first])/100,int(coords[first+1].rstrip("}"))/100))
    obstacle_index=s.STRtree(obstacles)
    coverage=s.union_all([s.box(x*1008-504,y*1008-504,x*1008+504,y*1008+504) for x,y in cells])
    # Sampling the buffered pavement keeps the face on the lawn even at cul-de-sacs.
    pts=[]
    for piece in s.get_parts(road.buffer(1.35)):
        for ring in [piece.exterior,*piece.interiors]:
            pts.extend(s.line_interpolate_point(ring,np.arange(0,ring.length,.6)))
    pts=np.asarray(pts)
    keep=s.contains(coverage.buffer(-2),pts)
    keep[obstacle_index.query(pts,predicate="dwithin",distance=.65)[0]]=False
    pts=pts[keep]
    drive_index=s.STRtree(drives)
    original=root.parent/"src/OpenGoffstown/Source/OpenGoffstown/Mailboxes.inc"
    occupied=[(int(x)/100,int(y)/100) for x,y in re.findall(r'\),(-?\d+),(-?\d+),',original.read_text())]
    assert len(occupied)==14
    fallback=[]
    dem={}
    for x,y in cells:
        path=root/"processed"/(f"Tile_{x}_{y}" if x or y else "alene-lane")
        dem[x,y]=(np.asarray(Image.open(path/"AleneLane.png"),float)-32768)/128 + town.elevation_base(path)-100
    posts=[]
    by_street={}
    missed=[]
    for (street,num),matches in sorted(homes.items()):
        if street not in lines:
            skipped.append((num,street,"no centerline")); continue
        # Locate shared developments by their named frontage. The town supplies
        # unit numbers but no unit-to-door mapping on these common parcels.
        if len(matches)>4:
            i,house=min(matches,key=lambda item:item[1].distance(lines[street]))
        else:
            i,house=max(matches,key=lambda item:item[1].area)
        parcel=lots[i]
        if street not in by_street:
            by_street[street]=pts[s.dwithin(pts,lines[street],15)]
        candidates=by_street[street]
        candidates=candidates[s.dwithin(candidates,parcel,15)]
        if not len(candidates):
            # The municipal street layer has gaps, particularly along Center Street.
            candidates=pts[s.dwithin(pts,parcel,15)]
            fallback.append((street,num))
        # Favor the driveway connected to this building, and the house side of the road.
        nearby=drive_index.query(house,predicate="dwithin",distance=12)
        drive=min((drives[j] for j in nearby),key=lambda d:d.distance(house)+d.distance(road),default=house)
        score=3*s.distance(candidates,parcel)+.2*s.distance(candidates,house)+s.distance(candidates,drive)
        def positions():
            if len(matches)<=4 and drive is not house and drive.distance(house)<5 and drive.distance(road)<2:
                # A shared or flag lot can end well short of the actual street.
                mouth=pts[s.dwithin(pts,drive,6)]
                for j in np.argsort(s.distance(mouth,drive)+.04*s.distance(mouth,house)+.4*s.distance(mouth,lines[street])):
                    yield mouth[j]
            for j in np.argsort(score):
                yield candidates[j]
            # Try the verge behind a sidewalk, or beside a driveway on a clipped lot.
            for distance in (2.8,4.2):
                piece=road.intersection(house.buffer(100))
                ring=piece.buffer(distance).boundary
                options=s.line_interpolate_point(ring,np.arange(0,ring.length,.75))
                options=options[s.dwithin(options,parcel,10) & s.contains(coverage,options)]
                options=options[s.distance(options,road)<distance+.1]
                rank=3*s.distance(options,parcel)+s.distance(options,drive)+.2*s.distance(options,house)
                for j in np.argsort(rank):
                    yield options[j]
            if drive is not house:
                ring=drive.buffer(1.1).boundary
                options=s.line_interpolate_point(ring,np.arange(0,ring.length,.6))
                options=options[s.contains(coverage.buffer(-2),options)]
                for j in np.argsort(s.distance(options,road)):
                    yield options[j]
        for p in positions():
            if len(obstacle_index.query(p,predicate="dwithin",distance=.65)): continue
            px,py=p.x,p.y
            if any((px-ox)**2+(py-oy)**2<1.3**2 for ox,oy in occupied): continue
            if p.distance(road)<1: continue
            edge=nearest_points(p,road if p.distance(road)<5 else drive)[1]
            if s.LineString([p,house.centroid]).intersection(road).length>3: continue
            x,y=math.floor((p.x+504)/1008),math.floor((p.y+504)/1008)
            u,v=p.x+504-x*1008,p.y+504-y*1008
            ix,iy=int(u),int(v)
            z=dem[x,y][iy:iy+2,ix:ix+2]
            h=np.array([1-v+iy,v-iy])@z@np.array([1-u+ix,u-ix])
            yaw=math.degrees(math.atan2(edge.y-p.y,edge.x-p.x))
            if p.distance(road)>5: print("Driveway only",street,num,round(p.distance(road)))
            posts.append((num,round(p.x*100),round(p.y*100),round(h*100),round(yaw,1),names[street]))
            occupied.append((px,py))
            break
        else: missed.append((street,num,"no clear position"))
    print("Centerline gaps",len(fallback))
    print(len(posts),"of",len(homes),"new addresses",len(missed),"omitted",missed[:20])
    print(len(skipped),"addresses skipped (unparsed number or street not on the centerline layer)",skipped[:10])
    if not posts:
        raise ValueError("No mailboxes were placed")
    out=root.parent/"src/OpenGoffstown/Source/OpenGoffstown/NeighborhoodMail.inc"
    with out.open("w") as f:
        f.write("// Generated by gis/neighborhood_mail.py. Site number, world XYZ (cm), road-facing yaw, street.\n")
        for n,x,y,z,yaw,name in posts:
            f.write(f'{{TEXT("{n}"),{x},{y},{z},{yaw},TEXT("{name}")}},\n')

if __name__=="__main__":
    generate()
