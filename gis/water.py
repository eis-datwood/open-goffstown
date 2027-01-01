"""Water bodies: unclipped town polygons, carved beds and per-pond surface levels.

Lidar bare earth is hydro-flattened inside lakes and rivers, so the DEM already holds the water
level there. carve() lowers the bed below that level for depth, and municipal.py later adds the depth
back (depth.npy, centimetres) to find the surface again. Levels for ponds are one number per pond."""
import json
from functools import lru_cache
from urllib.parse import urlencode
from urllib.request import urlopen

import numpy as np
import rasterio
import shapely as s
from affine import Affine
from rasterio.features import rasterize
from rasterio.windows import from_bounds
from scipy.ndimage import distance_transform_edt

import town

PAD = 48          # metres of margin so the distance to the shore is right at tile seams
BROOK_WIDTH = 1.8  # metres, centreline buffer for mapped streams that are lines only
LAYERS = {113: "River", 115: "Stream", 117: "Pond", 119: "Brook", 135: "Bridge"}


def fetch(layer):
    cache = town.raw / f"all-layer{layer}.json"
    if not cache.exists():
        out, offset = [], 0
        while True:
            params = urlencode(dict(f="json", where="1=1", outSR=26919, outFields="OBJECTID",
                                    returnGeometry="true", orderByFields="OBJECTID",
                                    resultOffset=offset, resultRecordCount=1000))
            result = json.load(urlopen(f"{town.base}/{layer}/query?{params}", timeout=120))
            if "error" in result: raise ValueError(result["error"])
            out += result["features"]
            offset += len(result["features"])
            if not result["features"] or not result.get("exceededTransferLimit"): break
        cache.write_text(json.dumps(out))
    return json.loads(cache.read_text())


@lru_cache(maxsize=None)
def shapes(layer):
    """Return {OBJECTID: geometry} in EPSG:26919, unclipped."""
    out = {}
    for f in fetch(layer):
        g = f["geometry"]
        if "rings" in g:
            geom = s.Polygon()
            for ring in g["rings"]:
                geom = geom.symmetric_difference(s.make_valid(s.Polygon(ring)))
        else:
            geom = s.MultiLineString(g["paths"])
        if not geom.is_empty: out[f["attributes"]["OBJECTID"]] = geom
    return out


@lru_cache(maxsize=None)
def tree(layer):
    items = shapes(layer)
    keys = list(items)
    return keys, s.STRtree([items[k] for k in keys])


def near(layer, bounds):
    keys, index = tree(layer)
    items = shapes(layer)
    return [(keys[i], items[keys[i]]) for i in index.query(s.box(*bounds))]


@lru_cache(maxsize=None)
def pond_levels():
    """Surface elevation of each pond in metres: the low end of the lidar inside it."""
    cache = town.raw / "water-levels.json"
    if cache.exists(): return {int(k): v for k, v in json.loads(cache.read_text()).items()}
    levels = {}
    with rasterio.open(town.raw / "terrain-town.tif") as dem:
        for key, poly in shapes(117).items():
            x0, y0, x1, y1 = poly.bounds
            w = from_bounds(x0 - 2, y0 - 2, x1 + 2, y1 + 2, dem.transform)
            a = dem.read(1, window=w, boundless=True, masked=True)
            if a.size == 0 or a.mask.all(): continue
            m = rasterize([(poly, 1)], out_shape=a.shape, transform=dem.window_transform(w)) == 1
            v = a[m & ~np.ma.getmaskarray(a)]
            if v.size: levels[key] = float(np.percentile(v.data if hasattr(v, "data") else v, 10))
    cache.write_text(json.dumps(levels))
    return levels


def carve(h, transform):
    """h: 1009x1009 DEM window in metres; transform: its affine. Returns (h, depth_cm or None)."""
    rows, cols = h.shape
    t = transform * Affine.translation(-PAD, -PAD)
    shape = (rows + 2 * PAD, cols + 2 * PAD)
    x0, y0 = t * (0, shape[0])
    x1, y1 = t * (shape[1], 0)
    bounds = (x0, y0, x1, y1)
    depth = np.zeros(shape, dtype="float32")
    flat = np.full(shape, np.inf, dtype="float32")   # ponds are levelled to one surface first

    def shore(polys, deepest, start, rate):
        polys = [p for p in polys if not p.is_empty]
        if not polys: return
        mask = rasterize([(p, 1) for p in polys], out_shape=shape, transform=t) == 1
        if not mask.any(): return
        dist = distance_transform_edt(mask)
        d = np.minimum(deepest, start + rate * dist)
        np.maximum(depth, np.where(mask, d, 0), out=depth)

    levels = pond_levels()
    ponds = near(117, bounds)
    for size, deepest in (("lake", 3.0), ("pond", 1.5), ("puddle", .7)):
        group = []
        for key, p in ponds:
            kind = "lake" if p.area >= 50000 else "pond" if p.area >= 2000 else "puddle"
            if kind == size: group.append(p)
            if kind == size and key in levels:
                m = rasterize([(p, 1)], out_shape=shape, transform=t) == 1
                np.minimum(flat, np.where(m, levels[key], np.inf).astype("float32"), out=flat)
        shore(group, deepest, .3, .16)
    shore([p for _, p in near(113, bounds)], 1.3, .3, .10)
    shore([p for _, p in near(115, bounds)], .5, .2, .08)
    brooks = [p.buffer(BROOK_WIDTH / 2) for _, p in near(119, bounds)]
    brooks = [b for b in brooks if not b.is_empty]
    if brooks:
        m = rasterize([(b, 1) for b in brooks], out_shape=shape, transform=t) == 1
        np.maximum(depth, np.where(m, .25, 0), out=depth)
    if not depth.any(): return h, None
    inner = (slice(PAD, PAD + rows), slice(PAD, PAD + cols))
    depth, flat = depth[inner], flat[inner]
    # Ponds have no lidar breaklines when small: set their bed from the pond level before carving.
    h = np.where(np.isfinite(flat), np.minimum(h, flat), h)
    bed = h - depth
    return bed, np.rint(depth * 100).astype("uint16")
