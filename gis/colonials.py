"""Place the detailed colonial exteriors from the town footprints.

Each house is its building footprint's oriented rectangle, turned so its front faces the
road. Colors and features come from gis/house-looks.csv (photo references, kept out of
the repository). Writes Colonials.inc, compiled into the game.
Run from the repository root: python gis/colonials.py
"""
import csv, json, math, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent.parent/"Local"/"gislibs"))
from shapely.geometry import LineString, Polygon, shape
from shapely.affinity import translate
import town

HERE = Path(__file__).parent
LOCAL = HERE/"processed"/"alene-lane"

# address: wing side seen from the road (-1 left, 1 right), siding, shutters, door, roof,
# garage door, features. Colors are approximations read from photos.
LOOKS = {
    "37 Alene Lane": (1, "F2F1EC", "1E1E20", "A33A32", "4A4D52", "7A2E2A", ""),
    "41 Alene Lane": (-1, "B5BFCB", "1E1E20", "1E1E20", "4A4D52", "B5BFCB", "pediment"),
    "43 Alene Lane": (-1, "EDE8D2", "1F2A4A", "F4F4F0", "7A6A58", "F4F4F0", "dormers"),
    "49 Alene Lane": (1, "F2F1EC", "3E3834", "1E1E20", "6B5A4A", "4A4D52", "porch bay"),
    "53 Alene Lane": (-1, "E8E2CE", "24446B", "F4F4F0", "6E7073", "E9E9E4", "granite"),
    "54 Alene Lane": (1, "C9B891", "1F2326", "F4F4F0", "77797C", "C9B891", "dormers pediment"),
    "56 Alene Lane": (1, "8C9BAD", "25354F", "F4F4F0", "767A80", "8C9BAD", "pediment"),
    "59 Alene Lane": (-1, "D7D3C8", "5B4742", "B5402F", "7B7E83", "D7D3C8", "pediment"),
    "65 Alene Lane": (-1, "E4DFCB", "3F5C8A", "4A74A8", "4A4D52", "E4DFCB", ""),
    "71 Alene Lane": (-1, "CDBFA3", "2F4A3A", "3A3A38", "6B5A4A", "EDEDE8", ""),
    "82 Alene Lane": (1, "EEE9CF", "8A8570", "9A8B6F", "6E7378", "EEE9CF", "pediment"),
    "83 Alene Lane": (1, "AFBBC4", "2B3A5C", "F0F0EC", "73767A", "AFBBC4", "pediment"),
    "93 Alene Lane": (-1, "D3D2C4", "34504A", "F0F0EC", "73767A", "EDEDE8", ""),
    # Not a colonial in life (a single-story cape): drawn with the colonial shell for now, in its colors.
    "10 Range Road": (-1, "F2F1EC", "3A3D40", "6B4A33", "6E6A64", "F2F1EC", "dormers"),
    # A raised ranch in life (solar roof, garage in the lower level, shed at the right end).
    "20 Range Road": (1, "C9CCCB", "7A4A52", "F4F4F0", "2B3550", "F4F4F0", ""),
    "21 Range Road": (1, "8E9FB5", "1E1E20", "B5683A", "4A4D52", "8E9FB5", ""),
    "31 Range Road": (1, "9FAEC4", "1E1E20", "A33A32", "4A4D52", "F4F4F0", ""),
    # A 1.5-story cape on the corner at the Tibbetts Hill bend with a hip-roofed west wing and an open
    # carport at the right. Drawn from a Blender model (blender/houses/1-tibbetts-hill-rd), so the colors
    # and features here only matter if the model is missing.
    "1 Tibbetts Hill Rd": (1, "F2F1EC", "1F2A4A", "3A3A38", "4A4D52", "F4F4F0", "pediment model=1-tibbetts-hill-rd/SM_House1_Tibbetts"),
}

# Houses outside the pilot tile: address -> (tile cell, parcel site number, parcel street, centerline street).
TILE_HOUSES = {"1 Tibbetts Hill Rd": ((1, 2), "1", "TIBBETTS HILL", "TIBBETTS HILL RD")}
TILE_CM = 100800

def tile_site(cell, number, parcel_street, road_street):
    """Footprint (world cm) of the building on a parcel, and the street centerline beside it."""
    raws = (HERE/"raw").glob("mail-*.json")
    feats = {("Parcels" if "Parcels" in r.name else "Streets"): json.load(r.open())["features"] for r in raws}
    to_cm = lambda ring: [((x-town.east)*100, (town.north-y)*100) for x, y in ring]
    lot = next(Polygon(to_cm(f["geometry"]["rings"][0])) for f in feats["Parcels"]
               if (f["attributes"]["D_GIS_ADDR_NUM"] or "").strip() == number
               and (f["attributes"]["D_GIS_FULL_STR"] or "").strip().upper() == parcel_street)
    x, y = cell
    data = json.load((HERE/"processed"/f"Tile_{x}_{y}"/"town-local.json").open())["layers"]["Building"]
    shapes = [translate(shape(g), x*TILE_CM, y*TILE_CM) for g in data.values()]
    footprint = max(shapes, key=lambda b: b.intersection(lot).area)
    lines = [LineString(to_cm(path)) for f in feats["Streets"]
             if (f["attributes"].get("Street_Name") or "").strip().upper() == road_street
             for path in f["geometry"]["paths"]]
    return footprint, min(lines, key=lambda l: l.distance(footprint.centroid))

# Roads without a traced centerline: the line runs between the houses on its two sides.
# Building ids come from the town parcel layer (street number and outline only).
RANGE_IDS = {"10": "5806", "20": "5952", "28": "5813", "32": "5812", "42": "5811", "50": "5810",
             "15": "5955", "58": "5809", "21": "5954", "31": "6036", "39": "5814", "45": "6037",
             "51": "6038", "57": "5815", "33": "6039"}


buildings = json.load((LOCAL/"town-local.json").open())["layers"]["Building"]
centerline = LineString([(float(r[1]), float(r[2])) for r in csv.reader((LOCAL/"splines.csv").open()) if r[0] == "Alene"])
addresses = {r["address"]: r["building_id"] for r in csv.DictReader((HERE/"addresses.csv").open())}
for number, key in RANGE_IDS.items(): addresses[f"{number} Range Road"] = key

def between(ids):
    """Centerline through the midpoints between each house and the nearest one across the road."""
    pts = [(int(n), shape(buildings[k]).centroid) for n, k in ids.items()]
    mids = []
    for n, c in pts:
        others = [o for m, o in pts if m % 2 != n % 2]
        if others:
            o = min(others, key=lambda q: c.distance(q))
            mids.append(((c.x+o.x)/2, (c.y+o.y)/2))
    mids = sorted(set(mids))
    axis = (mids[-1][0]-mids[0][0], mids[-1][1]-mids[0][1])
    mids.sort(key=lambda m: m[0]*axis[0]+m[1]*axis[1])
    return LineString(mids)
range_line = between(RANGE_IDS)

out = ["// Generated by gis/colonials.py. Address, tile cell X/Y, centre X/Y (cm), yaw, width, depth, wing side,",
       "// siding, shutters, door, roof, garage door, features. Local +X runs right as seen from the road, +Y toward the road.\n"]
for address, (wing, siding, shutters, door, roof, garage, features) in LOOKS.items():
    cell = (0, 0)
    if address in TILE_HOUSES:
        cell, number, parcel_street, road_street = TILE_HOUSES[address]
        footprint, road = tile_site(cell, number, parcel_street, road_street)
    else:
        footprint = shape(buildings[addresses[address]])
        road = range_line if "Range" in address else centerline
    c = footprint.centroid
    on = road.interpolate(road.project(c))
    fx, fy = on.x-c.x, on.y-c.y
    n = math.hypot(fx, fy); fx /= n; fy /= n
    rect = footprint.minimum_rotated_rectangle
    p = list(rect.exterior.coords)[:4]
    sides = [(p[1][0]-p[0][0], p[1][1]-p[0][1]), (p[2][0]-p[1][0], p[2][1]-p[1][1])]
    units = [(s[0]/math.hypot(*s), s[1]/math.hypot(*s), math.hypot(*s)) for s in sides]
    # The side whose direction is closest to the road direction is the depth.
    depth = max(units, key=lambda u: abs(u[0]*fx+u[1]*fy))
    width = [u for u in units if u is not depth][0]
    dx, dy, D = depth
    wx, wy, W = width
    if dx*fx+dy*fy < 0: dx, dy = -dx, -dy
    # Viewer faces the house (looking along -front); their right is (-d.y, d.x) with d = -front.
    rx, ry = fy, -fx
    if wx*rx+wy*ry < 0: wx, wy = -wx, -wy
    yaw = math.degrees(math.atan2(wy, wx))
    cx, cy = rect.centroid.x, rect.centroid.y
    out.append(f'{{TEXT("{address}"),{cell[0]},{cell[1]},{cx:.0f},{cy:.0f},{yaw:.1f},{W:.0f},{D:.0f},{wing},'
               f'TEXT("{siding}"),TEXT("{shutters}"),TEXT("{door}"),TEXT("{roof}"),TEXT("{garage}"),TEXT("{features}")}},')
    print(address, round(cx), round(cy), round(yaw), round(W), round(D))
(HERE.parent/"src/OpenGoffstown/Source/OpenGoffstown/Colonials.inc").write_text("\n".join(out)+"\n")
