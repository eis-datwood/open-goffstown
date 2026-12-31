"""List the 1008 m grid cells that hold town parcels or street centerlines (cached under raw/)."""
import json, sys
from urllib.parse import urlencode
from urllib.request import urlopen
sys.path.insert(0, "Local/gislibs")
import town

base = town.base.split("Planimetric_")[0]

def pages(service, fields):
    cache = town.raw / ("all-" + service.split("/")[0] + service.split("/")[-1] + ".json")
    if cache.exists():
        return json.loads(cache.read_text())
    out, off = [], 0
    while True:
        p = urlencode(dict(f="json", where="1=1", outSR=26919, outFields=fields,
                           returnGeometry="true", resultOffset=off, resultRecordCount=1000))
        r = json.load(urlopen(base + service + "/query?" + p, timeout=120))
        if "error" in r: raise ValueError(r["error"])
        out += r["features"]; off += len(r["features"])
        if not r["features"] or not r.get("exceededTransferLimit"): break
    cache.write_text(json.dumps(out))
    return out

def cells():
    got = set()
    for service, fields in (("Parcels_MassGIS_view/FeatureServer/1", "OBJECTID"),
                            ("Planimetric_Data_For_App_Feature_Layer_view/FeatureServer/150", "OBJECTID")):
        for f in pages(service, fields):
            g = f["geometry"]
            for ring in g.get("rings", []) + g.get("paths", []):
                for x, y in ring:
                    got.add((int(round((x - town.east) / 1008)), int(round((town.north - y) / 1008))))
    return sorted(got)

if __name__ == "__main__":
    c = cells()
    print(len(c), min(x for x, _ in c), max(x for x, _ in c), min(y for _, y in c), max(y for _, y in c))
