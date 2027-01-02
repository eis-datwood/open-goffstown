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
import water


def bake(x, y):
    key = f"Tile_{x}_{y}"
    folder = town.out.parent/key
    folder.mkdir(exist_ok=True)
    east, north = town.east+1008*x, town.north-1008*y
    with rasterio.open(town.raw/"terrain-town.tif") as dem:
        i,j = dem.index(east,north)
        assert dem.crs.to_epsg()==26919 and dem.res==(1,1)
        h = dem.read(1,window=((i-504,i+505),(j-504,j+505)),masked=True)
        assert h.shape==(1009,1009)
        window = ((i-504,i+505),(j-504,j+505))
        if h.mask.any():
            # Edge of the lidar coverage: fill gaps with the nearest valid rows so the tile still bakes.
            print(key,"filled",int(h.mask.sum()),"cells without lidar",flush=True)
            h = np.ma.filled(h.astype(float),np.nan)
            for _ in range(4):
                for a in (0,1):
                    for d in (1,-1):
                        r = np.roll(h,d,axis=a)
                        h = np.where(np.isnan(h),r,h)
            h = np.nan_to_num(h,nan=float(np.nanmean(h)) if not np.isnan(h).all() else 100.0)
        h, depth = water.carve(np.asarray(h,dtype=float), dem.window_transform(window))
        (folder/"depth.npy").unlink(missing_ok=True)
        if depth is not None: np.save(folder/"depth.npy",depth)
        # 16 bits hold 512 m around the base. Tiles with high hills carry their own base.
        lo, hi = float(h.min()), float(h.max())
        base = 100.0 if lo > -156+100 and hi < 100+255 else float(np.ceil((lo+hi)/20)*10)
        assert hi-lo < 500
        (folder/"base.txt").unlink(missing_ok=True)
        if base != 100.0: (folder/"base.txt").write_text(str(base))
        z = np.rint((h.astype(float)-base)*128+32768)
        assert z.min()>=0 and z.max()<=65535
        Image.fromarray(np.asarray(z,dtype="uint16")).save(folder/"AleneLane.png")
    data = {}
    extra = {138:"Parking",140:"GravelParking",142:"Sidewalk",144:"Walkway",150:"Centerline",113:"River",115:"Stream",117:"Pond",119:"Brook",135:"Bridge"}
    for layer in (17,136,139,19,108,134,2,0,*extra):
        items = dict(town.features(layer,east,north,town.raw/key))
        name = extra.get(layer) or town.layers[layer]
        print(key,name,len(items),flush=True)
        if layer==17:
            for k,g in items.items():
                if g.area>1000:
                    print(k,round(g.area),g.centroid.x+x*1008,g.centroid.y+y*1008,flush=True)
        if layer in water.LAYERS and not items: continue
        data[name] = {k:mapping(scale(g,100,100,origin=(0,0))) for k,g in items.items()}
    text = json.dumps(dict(units="cm",axes=["east","south"],origin_26919=[east,north],layers=data))
    target = folder/"town-local.json"
    if not target.exists() or target.read_text()!=text: target.write_text(text)


def meshes(key):
    folder = town.out.parent/key
    ground, local = folder/"TownGround.bgra", folder/"town-local.json"
    # Up to date only if the meshes are newer than the bake, the height data and the scripts that make them.
    inputs = [local,town.root/"municipal.py",town.root/"water.py",folder/"depth.npy"]
    built = folder/"municipal.bin"
    if ground.exists() and built.exists() and all(built.stat().st_mtime > f.stat().st_mtime for f in inputs if f.exists()) \
            and ground.stat().st_mtime > local.stat().st_mtime: return True
    for script in ("municipal.py","ground.py"):
        if subprocess.run([sys.executable,town.root/script,"--town","--tile",key]).returncode:
            print("MESH FAILED",key,flush=True)
            return False
    return True


if __name__=="__main__":
    only = "--meshes-only" in sys.argv
    pairs = [a for a in sys.argv[1:] if a!="--meshes-only"] or (town.root/"tiles.csv").read_text().splitlines()
    for pair in ([] if only else pairs):
        bake(*map(int,pair.split(",")))
    failed = [p for p in pairs if not meshes("Tile_"+p.replace(",","_"))]
    print("failed tiles:",failed)
