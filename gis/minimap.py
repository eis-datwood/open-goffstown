from pathlib import Path
import json
from PIL import Image, ImageDraw

# One indexed pixel per two metres. Only visible sheets need a GPU texture.
folder = Path(__file__).resolve().parent
out = folder.parent/"src/OpenGoffstown/Content/OpenGoffstown/LocalGIS/Atlas"
out.mkdir(parents=True,exist_ok=True)
manifest = (folder/"tiles.csv").read_text()
for line in manifest.splitlines():
    tx,ty = map(int,line.split(","))
    tile = folder/"processed"/f"Tile_{tx}_{ty}"
    image = Image.new("L",(504,504))
    draw = ImageDraw.Draw(image)
    layers = json.loads((tile/"town-local.json").read_text())["layers"]
    for kind, value in [("GravelParking",1),("Parking",1),("Driveway",1),("Road",2),("Building",3),("Outbuilding",3)]:
        for feature in layers.get(kind,{}).values():
            coords = feature["coordinates"]
            for polygon in coords if feature["type"] == "MultiPolygon" else [coords]:
                for i, ring in enumerate(polygon):
                    draw.polygon([(252+x/200,252+y/200) for x,y in ring],0 if i else value)
    (out/(tile.name+".bin")).write_bytes(image.tobytes())
(out/"tiles.csv").write_text(manifest)
