"""Add street centerlines (layer 150) to baked tiles that predate them."""
import json, sys
from shapely.geometry import mapping
from shapely.affinity import scale
import town

def add(x, y):
    key = f"Tile_{x}_{y}" if x or y else "alene-lane"
    path = town.out.parent/key/"town-local.json"
    data = json.loads(path.read_text())
    if "Centerline" in data["layers"]: return
    east, north = town.east+1008*x, town.north-1008*y
    items = dict(town.features(150, east, north, town.raw/(key if x or y else ".")))
    data["layers"]["Centerline"] = {k: mapping(scale(g,100,100,origin=(0,0))) for k,g in items.items()}
    path.write_text(json.dumps(data))
    print(key, len(items), flush=True)

if __name__ == "__main__":
    add(0, 0)
    for line in (town.root/"tiles.csv").read_text().splitlines():
        add(*map(int, line.split(",")))
