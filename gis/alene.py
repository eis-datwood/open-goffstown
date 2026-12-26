"""Build the Alene Lane landscape and road reference from cached public datasets."""
from pathlib import Path
import csv
from urllib.request import urlretrieve

import numpy as np
from PIL import Image, ImageDraw
from pyproj import Transformer
import rasterio
import shapefile

root = Path(__file__).resolve().parent
raw = root / "raw"
out = root / "processed/alene-lane"
raw.mkdir(exist_ok=True)
out.mkdir(parents=True, exist_ok=True)
with (root / "sources.csv").open() as stream:
    for row in csv.DictReader(stream):
        if row["id"] not in ("terrain.tif", "roads.zip"):
            continue
        path = raw / row["id"]
        if not path.exists():
            urlretrieve(row["dataset_url"], path.with_suffix(".part"))
            path.with_suffix(".part").replace(path)

# Origin at the center sample. Raster columns east, rows south.
east, north, base = 290820.5, 4768560.5, 100
half = 504
size = 2 * half + 1
with rasterio.open(raw / "terrain.tif") as dem:
    assert dem.crs.to_epsg() == 26919 and dem.res == (1, 1)
    i, j = dem.index(east, north)
    assert np.allclose(dem.xy(i, j), (east, north), atol=.001, rtol=0)
    h = dem.read(1, window=((i-half,i+half+1),(j-half,j+half+1)), masked=True)
    assert h.shape == (size, size) and not h.mask.any()
    h = np.asarray(h, dtype=float)

encoded = np.rint((h-base)*128 + 32768)
assert encoded.min() >= 0 and encoded.max() <= 65535
png = out / "AleneLane.png"
Image.fromarray(encoded.astype("uint16")).save(png)
decoded = (np.array(Image.open(png), dtype=float)-32768)/128 + base
assert np.max(abs(decoded-h)) <= 1/256

south, right = np.gradient(h)
light = (right + south + 0.55) / np.sqrt(1 + right**2 + south**2)
preview = Image.fromarray(np.clip(70+light*140,0,255).astype("uint8")).convert("RGB")
draw = ImageDraw.Draw(preview)
project = Transformer.from_crs(4269,26919,always_xy=True)
with shapefile.Reader(str(raw / "roads.zip")) as roads:
    matches = [s.shape for s in roads.iterShapeRecords() if s.record.FULLNAME == "Alene Ln"]
road, = matches
assert len(road.parts) == 1
xy = np.array([project.transform(*p) for p in road.points])
xy = (xy - [east,north]) * [1,-1]
assert abs(xy).max() < half
distance = np.r_[0,np.cumsum(np.linalg.norm(np.diff(xy,axis=0),axis=1))]
draw.line([tuple(p) for p in xy+half], fill="#ff4920", width=4)
preview.save(out / "Relief.png")
with (out / "AleneLane.csv").open("w", newline="") as stream:
    writer = csv.writer(stream)
    writer.writerow(["distance_m","x_cm","y_cm","ground_z_cm"])
    for d,(x,y) in zip(distance,xy):
        z = h[half+round(y),half+round(x)]-base
        writer.writerow([round(d,2), round(x*100), round(y*100), round(z*100)])
print(f"{size} square, elevation {h.min():.2f} to {h.max():.2f} m, road {distance[-1]:.1f} m")
