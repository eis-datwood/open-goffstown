"""Generate decorative vegetation for a processed tile, e.g. python gis/woodland.py 1,2."""
import json
from pathlib import Path
import sys

import numpy as np
from PIL import Image
from scipy.ndimage import map_coordinates, gaussian_filter
from rasterio.features import rasterize
from rasterio.transform import from_origin
from scipy.spatial import cKDTree
import shapely as s
from shapely.geometry import shape
import town


def generate(x, y):
    root = Path(__file__).resolve().parent
    tile = f"Tile_{x}_{y}"
    center = (x,y) == (0,0)
    folder = root / "processed" / ("alene-lane" if center else tile)
    dest = root.parent / "src/OpenGoffstown/Content/OpenGoffstown/LocalGIS/Trees"
    layers = json.loads((folder / "town-local.json").read_text())["layers"]

    def area(*names):
        return s.union_all([shape(g) for name in names for g in layers.get(name, {}).values()])

    cover = area("Vegetation")
    roads = area("Road")
    blocked = area("Driveway", "Building", "Outbuilding", "Deck", "Walkway", "Parking",
                   "GravelParking", "Sidewalk", "Unpaved", "River", "Pond", "Brook", "Bridge")
    source = root.parent / "src/OpenGoffstown/Source/OpenGoffstown"
    def coordinates(name):
        return np.array([list(map(float, line.strip("{},").split(",")[:2]))
                         for line in (source/name).read_text().splitlines() if line.startswith("{")])
    corridor = s.LineString(coordinates("Corridor.inc") - [x*100800,y*100800])
    forest = cover.difference(blocked.buffer(300)).difference(corridor.buffer(7000))
    band = roads.buffer(3000)
    woods = forest.intersection(band)
    interior = forest.difference(band)
    # GroundCover samples world XY from negative to positive Y, one pixel per half metre.
    floor = forest.difference(roads.buffer(170))
    mask = np.zeros((2017,2017),np.uint8)
    if not floor.is_empty:
        rasterize([(floor, 255)], out=mask, transform=from_origin(-50425,50425,50,50))
        mask = mask[::-1]
    soft = gaussian_filter(mask.astype(np.float32), 3, mode="nearest")
    soft[mask == 0] = 0
    pixels = Image.fromarray(soft.astype(np.uint8)).resize((2048,2048), Image.Resampling.BILINEAR)
    (folder/"Woodland.mask").write_bytes(pixels.tobytes())
    existing = coordinates("Trees.inc") if center else np.fromfile(dest / f"{tile}.bin", "<f4").reshape(-1, 6)[:, :2]
    dem = (np.asarray(Image.open(folder / "AleneLane.png"), float)-32768)*100/128
    dem += (town.elevation_base(folder)-100)*100
    rng = np.random.default_rng([3045, x % 65536, y % 65536])
    rows = []
    # Distances in cm. Jitter within a grid keeps a minimum gap within each layer.
    for kind, step, clearance, gap, low, high in [
        (0, 710, 520, 450, 1150, 1700), (1, 430, 320, 190, 270, 620),
        (3, 230, 200, 90, 75, 165),
        (0, 1450, 0, 520, 1150, 1800), (1, 1120, 0, 240, 240, 610),
        (3, 840, 0, 110, 65, 145)
    ]:
        allowed = woods.difference(roads.buffer(clearance)) if clearance else interior
        s.prepare(allowed)
        pts = np.mgrid[-49800:49800:step, -49800:49800:step].reshape(2, -1).T
        pts = pts + rng.uniform(-.29, .29, pts.shape)*step
        pts = pts[(np.abs(pts)<50300).all(axis=1) & s.contains_xy(allowed, *pts.T)]
        pts = pts[cKDTree(existing).query(pts)[0] > gap]
        if kind == 3:
            # Leave breaks in brush and concentrate it along the outer edge.
            if clearance:
                pts = pts[s.dwithin(roads, s.points(pts), 1400)]
            pts = pts[np.sin((pts[:, 0]+100800*x)/560)+np.cos((pts[:, 1]+100800*y)/430) > -.35]
        existing = np.vstack((existing, pts))
        z = map_coordinates(dem, pts.T[::-1]/100+504, order=1)
        n = len(pts)
        types = rng.integers(1, 3, n) if kind == 1 else np.full(n, kind)
        rows.append(np.column_stack((pts, z-5, rng.uniform(low, high, n), rng.uniform(0, 360, n), types)))
    records = np.vstack(rows).astype("<f4")
    assert np.isfinite(records).all()
    counts = np.bincount(records[:, 5].astype(int), minlength=4)
    print(tile, counts, flush=True)
    records.tofile(dest / f"Woodland_{x}_{y}.bin")
    return counts


if __name__ == "__main__":
    if sys.argv[1] == "--all":
        from concurrent.futures import ProcessPoolExecutor
        cells = [(0,0)] + [tuple(map(int, c.split(","))) for c in Path(__file__).with_name("tiles.csv").read_text().splitlines()]
        with ProcessPoolExecutor(max_workers=5) as pool:
            print("Total", np.sum(list(pool.map(generate, *zip(*cells))), axis=0))
    else:
        generate(*map(int, sys.argv[1].split(",")))
