"""Water bodies: unclipped town polygons, carved beds and per-pond surface levels.

Lidar bare earth is hydro-flattened inside lakes and rivers, so the DEM already holds the water
level there. carve() lowers the bed below that level for depth, and municipal.py later adds the depth
back (depth.npy, centimetres) to find the surface again. Levels for ponds are one number per pond."""
import json
from functools import lru_cache
from urllib.parse import urlencode
from urllib.request import urlopen

import numpy as np
from scipy.spatial import cKDTree
from scipy.interpolate import LinearNDInterpolator, NearestNDInterpolator
import rasterio
import shapely as s
from shapely import affinity
from affine import Affine
from rasterio.features import rasterize
from rasterio.windows import from_bounds
from scipy.ndimage import distance_transform_edt

import town

PAD = 320         # metres of margin so the distance to the shore is right at tile seams
BROOK_WIDTH = 1.8  # metres, centreline buffer for mapped streams that are lines only
# Measured maximum depths in metres for lakes that have a survey, keyed by the town's Pond OBJECTID.
# Glen Lake (Goffstown): maximum 52.1 ft, mean 19.5 ft (Long Term Variable Milfoil Management and Control Plan, 2008).
LAKE_DEPTHS = {316: 15.9}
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


BATHY = "https://nhgeodata.unh.edu/nhgeodata/rest/services/EDP/Bathymetry_Lakes/MapServer/0"


@lru_cache(maxsize=None)
def bathy_lines():
    """NH DES surveyed depth contours near the town: [(LineString, depth metres)]."""
    cache = town.raw / "all-bathymetry.json"
    if not cache.exists():
        params = urlencode(dict(f="json", geometry="284000,4760000,297500,4772500", geometryType="esriGeometryEnvelope",
                                inSR=26919, outSR=26919, where="1=1", outFields="LAKE,DEPTH", returnGeometry="true"))
        result = json.load(urlopen(BATHY + "/query?" + params, timeout=120))
        if "error" in result or result.get("exceededTransferLimit"): raise ValueError(result.get("error", "Incomplete"))
        cache.write_text(json.dumps(result["features"]))
    out = []
    for f in json.loads(cache.read_text()):
        g = f["geometry"]
        out.append((s.MultiLineString(g["paths"]), float(f["attributes"]["DEPTH"]) * .3048))
    return out


@lru_cache(maxsize=None)
def bathy_model(layer, key):
    """Depth in metres at any point of a surveyed water polygon, or None if it has no survey."""
    poly = shapes(layer)[key]
    zone = poly.buffer(6)
    pts, vals = [], []
    contour = []
    for line, d in bathy_lines():
        if zone.intersects(line) and zone.contains(s.Point(line.geoms[0].coords[0])):
            c = s.get_coordinates(s.segmentize(line, 5))
            pts.append(c); vals.append(np.full(len(c), d)); contour.append(c)
    if not pts or max(v[0] for v in vals) <= 0: return None
    edge = s.get_coordinates(s.segmentize(poly.boundary, 5))
    pts.append(edge); vals.append(np.zeros(len(edge)))
    pts, vals = np.vstack(pts), np.concatenate(vals)
    lin = LinearNDInterpolator(pts, vals)
    tree_ = cKDTree(np.vstack(contour))
    def model(x, y):
        # Only trust the survey near its contours; NaN elsewhere (the default profile applies).
        v = lin(x, y)
        far = tree_.query(np.column_stack((x, y)))[0] > 150
        return np.where(far, np.nan, v)
    return model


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
    for key, p in ponds:
        if key in LAKE_DEPTHS:
            # A bowl: depth grows with distance from the shore up to the surveyed maximum.
            mask = rasterize([(p, 1)], out_shape=shape, transform=t) == 1
            if not mask.any(): continue
            if key in levels:
                np.minimum(flat, np.where(mask, levels[key], np.inf).astype("float32"), out=flat)
            radius = min(300.0, s.maximum_inscribed_circle(p, 1).length)
            dist = distance_transform_edt(mask)
            np.maximum(depth, np.where(mask, .3 + (LAKE_DEPTHS[key] - .3) * np.minimum(1, dist / radius), 0), out=depth)
    for size, deepest in (("lake", 3.0), ("pond", 1.5), ("puddle", .7)):
        group = []
        for key, p in ponds:
            if key in LAKE_DEPTHS: continue
            kind = "lake" if p.area >= 50000 else "pond" if p.area >= 2000 else "puddle"
            if kind == size: group.append(p)
            if kind == size and key in levels:
                m = rasterize([(p, 1)], out_shape=shape, transform=t) == 1
                np.minimum(flat, np.where(m, levels[key], np.inf).astype("float32"), out=flat)
        shore(group, deepest, .3, .16)
    shore([p for _, p in near(113, bounds)], 1.3, .3, .10)
    shore([p for _, p in near(115, bounds)], .5, .2, .08)
    cols_ = np.arange(shape[1]) + .5
    rows_ = np.arange(shape[0]) + .5
    for layer in (117, 113, 115):
        for key, p in near(layer, bounds):
            model = bathy_model(layer, key)
            if model is None: continue
            mask = rasterize([(p, 1)], out_shape=shape, transform=t) == 1
            if not mask.any(): continue
            r, c = np.nonzero(mask)
            x, y = t.c + t.a * cols_[c], t.f + t.e * rows_[r]
            d = model(x, y)
            depth[r, c] = np.where(np.isnan(d), depth[r, c], np.maximum(.3, d))
            if layer == 117 and key in levels:
                np.minimum(flat, np.where(mask, levels[key], np.inf).astype("float32"), out=flat)
    brooks = [p.buffer(BROOK_WIDTH / 2) for _, p in near(119, bounds)]
    brooks = [b for b in brooks if not b.is_empty]
    if brooks:
        m = rasterize([(b, 1) for b in brooks], out_shape=shape, transform=t) == 1
        np.maximum(depth, np.where(m, .25, 0), out=depth)
    # Keep the banks at the road: the lidar ground at each end of a bridge must stay as it is,
    # or the road drops into the channel before the deck starts.
    approaches = []
    for _, b in near(135, bounds):
        for part in s.get_parts(b):
            if part.geom_type != "Polygon" or part.area < 30: continue
            rect = np.array(part.minimum_rotated_rectangle.exterior.coords)[:4]
            sides = np.diff(np.vstack((rect, rect[:1])), axis=0)
            axis = sides[np.linalg.norm(sides, axis=1).argmax()]
            axis = axis / np.linalg.norm(axis)
            for sign in (-1, 1):
                moved = affinity.translate(part, *(axis * sign * 8))
                approaches.append(moved.difference(part))
    approaches = [a for a in approaches if not a.is_empty]
    if approaches:
        m = rasterize([(a, 1) for a in approaches], out_shape=shape, transform=t) == 1
        depth[m] = 0
        flat[m] = np.inf
    # The lidar ground drops into the channel right at each abutment, which tears the road.
    # Level the last 3 m under the deck and the approach to the height of the ground just beyond.
    hp = np.pad(h, PAD, mode="edge")
    for _, b in near(135, bounds):
        for part in s.get_parts(b):
            if part.geom_type != "Polygon" or part.area < 30: continue
            rect = np.array(part.minimum_rotated_rectangle.exterior.coords)[:4]
            sides = np.diff(np.vstack((rect, rect[:1])), axis=0)
            axis = sides[np.linalg.norm(sides, axis=1).argmax()]
            axis = axis / np.linalg.norm(axis)
            for sign in (-1, 1):
                ring = affinity.translate(part, *(axis * sign * 8)).difference(part)
                inner = part.difference(affinity.translate(part, *(-axis * sign * 3)))
                beyond = affinity.translate(part, *(axis * sign * 8)).difference(affinity.translate(part, *(axis * sign * 4))).difference(part)
                if beyond.is_empty: continue
                ref = rasterize([(beyond, 1)], out_shape=shape, transform=t) == 1
                zone = rasterize([(s.union_all([ring, inner]), 1)], out_shape=shape, transform=t) == 1
                if ref.any() and zone.any():
                    hp[zone] = np.median(hp[ref])
    h = hp[PAD:PAD + rows, PAD:PAD + cols]
    if not depth.any(): return h, None
    inner = (slice(PAD, PAD + rows), slice(PAD, PAD + cols))
    depth, flat = depth[inner], flat[inner]
    # Ponds have no lidar breaklines when small: set their bed from the pond level before carving.
    h = np.where(np.isfinite(flat), np.minimum(h, flat), h)
    bed = h - depth
    return bed, np.rint(depth * 100).astype("uint16")
