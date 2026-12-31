"""Clip Goffstown planimetric features to the Unreal landscape and compare shells."""
import csv
import json
from pathlib import Path
from urllib.parse import urlencode
from urllib.request import urlopen

from shapely import MultiLineString, Point, Polygon, box, make_valid
from shapely.geometry import mapping
from shapely.affinity import affine_transform, rotate

base = ("https://services.arcgis.com/9Ryy1DsyVOP8MR2j/arcgis/rest/services/"
        "Planimetric_Data_For_App_Feature_Layer_view/FeatureServer")
root = Path(__file__).resolve().parent
out = root / "processed/alene-lane"
raw = root / "raw"


def elevation_base(folder):
    """Elevation in metres that heightmap value 32768 stands for. Tiles with high hills carry base.txt."""
    p = Path(folder) / "base.txt"
    return float(p.read_text()) if p.exists() else 100.0
east, north = 290820.5, 4768560.5
extent = box(-504, -504, 504, 504)
layers = {0:"Vegetation", 2:"Tree", 136:"Road", 134:"Unpaved", 139:"Driveway",
          108:"Deck", 19:"Outbuilding", 17:"Building"}


def features(layer, east=east, north=north, raw=raw):
    raw.mkdir(parents=True,exist_ok=True)
    cache = raw / f"goff{layer}.json"
    if not cache.exists():
        params = urlencode(dict(f="json", geometryType="esriGeometryEnvelope",
            geometry=f"{east-504},{north-504},{east+504},{north+504}",
            inSR=26919, outSR=26919, outFields="OBJECTID", returnGeometry="true"))
        with urlopen(f"{base}/{layer}/query?{params}", timeout=60) as response:
            result = json.load(response)
        if "error" in result or result.get("exceededTransferLimit"):
            raise ValueError(result.get("error", "Incomplete layer"))
        cache.write_text(json.dumps(result))
    data = json.loads(cache.read_text())
    if data.get("features")==[] and not data.get("exceededTransferLimit"): return
    assert data["spatialReference"]["wkid"] == 26919 and not data.get("exceededTransferLimit")
    for f in data["features"]:
        g = f["geometry"]
        if "rings" in g:
            shape = Polygon()
            for ring in g["rings"]:
                shape = shape.symmetric_difference(make_valid(Polygon(ring)))
        elif "paths" in g:
            shape = MultiLineString(g["paths"])
        else:
            shape = Point(g["x"], g["y"])
        local = affine_transform(shape, [1,0,0,-1,-east,north]).intersection(extent)
        if not local.is_empty:
            yield f["attributes"]["OBJECTID"], local


def svg(g):
    if g.geom_type == "Point":
        return f'<circle cx="{g.x}" cy="{g.y}" r="2"/>'
    if g.geom_type == "Polygon":
        paths = ["M"+" ".join(f"{x:.2f},{y:.2f}" for x,y in r.coords)+"Z"
                 for r in [g.exterior,*g.interiors]]
        return '<path fill-rule="evenodd" d="'+" ".join(paths)+'"/>'
    return "".join(svg(p) for p in getattr(g,"geoms",[]))


if __name__ == "__main__":
    town = {name:dict(features(i)) for i,name in layers.items()}
    print({name:len(items) for name,items in town.items()})
    with (out/"town-local.json").open("w") as file:
        json.dump({"units":"cm","origin_26919":[east,north],"axes":["east","south"],
                   "layers":{name:{key:mapping(affine_transform(g,[100,0,0,100,0,0]))
                                   for key,g in shapes.items()} for name,shapes in town.items()}},file)

    buildings = town["Building"]
    town["Pilot"] = {}
    with (out/"houses.csv").open() as source, (out/"comparison.csv").open("w",newline="") as file:
        writer = csv.writer(file)
        writer.writerow(["shell","town_candidate","center_distance_m","overlap_iou","town_area_m2"])
        for i,row in enumerate(csv.reader(source),1):
            x,y,_,length,width,yaw,_ = map(float,row)
            footprint = rotate(box((x-length/2)/100,(y-width/2)/100,
                                   (x+length/2)/100,(y+width/2)/100),yaw)
            town["Pilot"][i] = footprint
            key = min(buildings,key=lambda k:footprint.centroid.distance(buildings[k].centroid))
            g = buildings[key]
            distance = footprint.centroid.distance(g.centroid)
            iou = footprint.intersection(g).area / footprint.union(g).area
            writer.writerow([i,key,round(distance,2),round(iou,3),round(g.area,1)])

    colors = ["#bdcfad","#698c59","#62676e","#ba975e","#9ba1ab","#e9ae57","#91664e","#006c77","#da3929"]
    buttons, groups = [], []
    for (name,items),color in zip(town.items(),colors):
        buttons.append(f'<label><input type="checkbox" checked onchange="document.getElementById(\'{name}\').style.display=this.checked?\'\':\'none\'">{name}</label>')
        fill = "none" if name == "Pilot" else color
        groups.append(f'<g id="{name}" fill="{fill}" stroke="{color}" stroke-width="{0.9 if name=="Pilot" else 0.18}">')
        for key,g in items.items():
            groups.append(f'<g><title>{name} {key}</title>{svg(g)}</g>')
        groups.append("</g>")
    (out/"comparison.html").write_text("""<!doctype html><meta charset="utf-8">
    <title>Alene Lane | Footprint review</title>
    <style>body{font:16px system-ui;background:#f8f5ee;text-align:center}svg{display:block;width:100%;height:80vh}label,button{margin:5px}</style>
    <h2>Alene Lane · Footprint review</h2>
    <p>Town buildings in teal · Pilot shells outlined in red · North up · Hover for IDs</p>
    <button onclick="document.querySelector('svg').setAttribute('viewBox','-504 -504 1008 1008')">Full terrain</button>
    <button onclick="document.querySelector('svg').setAttribute('viewBox','-110 -310 275 625')">Street</button>
    """+"".join(buttons)+'<svg viewBox="-110 -310 275 625">'+"".join(groups)+'</svg><footer>Town of Goffstown · Planimetric Data · Local review</footer>',encoding="utf8")
