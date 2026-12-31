from pathlib import Path
import json
from PIL import Image, ImageDraw

# Town map sheets, one per 1008 m tile. Smooth-edged RGB: a detailed sheet at 0.5 m per pixel
# for close zoom and an overview sheet at 2 m per pixel for the corner minimap and wide views.
folder = Path(__file__).resolve().parent
out = folder.parent/"src/OpenGoffstown/Content/OpenGoffstown/LocalGIS/Atlas"
out.mkdir(parents=True,exist_ok=True)
manifest = (folder/"tiles.csv").read_text()
COLORS = {"ground":(28,64,62),"Parking":(86,120,122),"Road":(211,226,220),"Building":(199,158,108)}
DETAIL, SUPER = 2016, 2
LAYERS = [("GravelParking","Parking"),("Parking","Parking"),("Driveway","Parking"),("Road","Road"),("Building","Building"),("Outbuilding","Building")]

def render(folder_name, name):
    size = DETAIL*SUPER
    image = Image.new("RGB",(size,size),COLORS["ground"])
    draw = ImageDraw.Draw(image)
    layers = json.loads((folder/"processed"/folder_name/"town-local.json").read_text())["layers"]
    k = size/100800
    for kind, color in LAYERS:
        for feature in layers.get(kind,{}).values():
            coords = feature["coordinates"]
            for polygon in coords if feature["type"] == "MultiPolygon" else [coords]:
                for i, ring in enumerate(polygon):
                    draw.polygon([(size/2+x*k,size/2+y*k) for x,y in ring],COLORS["ground"] if i else COLORS[color])
    detail = image.resize((DETAIL,DETAIL),Image.LANCZOS)
    (out/(name+".bin")).write_bytes(detail.tobytes())
    (out/(name+"_lo.bin")).write_bytes(detail.resize((504,504),Image.LANCZOS).tobytes())

render("alene-lane","Tile_0_0")
for line in manifest.splitlines():
    tx,ty = map(int,line.split(","))
    render(f"Tile_{tx}_{ty}",f"Tile_{tx}_{ty}")
(out/"tiles.csv").write_text(manifest)
