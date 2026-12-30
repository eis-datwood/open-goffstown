"""Bake neighbor maps in pilot-local coordinates for Unreal level streaming."""
import sys
import json
import subprocess
import numpy as np
import rasterio
from PIL import Image
from shapely.geometry import mapping
from shapely.affinity import scale
import town


def bake(x, y):
    key = f"Tile_{x}_{y}"
    folder = town.out.parent/key
    folder.mkdir(exist_ok=True)
    east, north = town.east+1008*x, town.north-1008*y
    with rasterio.open(town.raw/"terrain.tif") as dem:
        i,j = dem.index(east,north)
        assert dem.crs.to_epsg()==26919 and dem.res==(1,1)
        h = dem.read(1,window=((i-504,i+505),(j-504,j+505)),masked=True)
        assert h.shape==(1009,1009) and not h.mask.any()
        z = np.rint((h.astype(float)-100)*128+32768)
        assert z.min()>=0 and z.max()<=65535
        Image.fromarray(np.asarray(z,dtype="uint16")).save(folder/"AleneLane.png")
    data = {}
    extra = {138:"Parking",140:"GravelParking",142:"Sidewalk",144:"Walkway"}
    for layer in (17,136,139,19,108,134,2,0,*extra):
        items = dict(town.features(layer,east,north,town.raw/key))
        name = extra.get(layer) or town.layers[layer]
        print(key,name,len(items),flush=True)
        if layer==17:
            for k,g in items.items():
                if g.area>1000:
                    print(k,round(g.area),g.centroid.x+x*1008,g.centroid.y+y*1008,flush=True)
        data[name] = {k:mapping(scale(g,100,100,origin=(0,0))) for k,g in items.items()}
    (folder/"town-local.json").write_text(json.dumps(dict(units="cm",axes=["east","south"],
        origin_26919=[east,north],layers=data)))


def meshes(key):
    for script in ("municipal.py","ground.py"):
        subprocess.run([sys.executable,town.root/script,"--town","--tile",key],check=True)


if __name__=="__main__":
    pairs = sys.argv[1:] or (town.root/"tiles.csv").read_text().splitlines()
    for pair in pairs:
        bake(*map(int,pair.split(",")))
    for pair in pairs:
        meshes("Tile_"+pair.replace(",","_"))
