"""Draws the game icon (original artwork) to docs/brand/icon.png and the Windows .ico."""
import math
from pathlib import Path
from PIL import Image, ImageDraw

S = 1024
ROOT = Path(__file__).resolve().parent.parent
img = Image.new("RGBA", (S, S), (16, 60, 53, 255))
d = ImageDraw.Draw(img)
# sky glow and sun rays
cx, cy = S // 2, 640
for i in range(15):
    a = math.radians(188 + i * 12.8)
    w = math.radians(3.2)
    r = 900
    d.polygon([(cx, cy), (cx + r * math.cos(a - w), cy + r * math.sin(a - w)), (cx + r * math.cos(a + w), cy + r * math.sin(a + w))], fill=(32, 92, 78, 255))
d.ellipse((cx - 150, cy - 150, cx + 150, cy + 150), fill=(255, 206, 128, 255))
# ridgeline and foreground hill
d.polygon([(0, 700), (170, 560), (300, 650), (470, 500), (640, 640), (800, 540), (S, 680), (S, S), (0, S)], fill=(34, 98, 84, 255))
d.polygon([(0, 800), (260, 720), (560, 790), (S, 710), (S, S), (0, S)], fill=(10, 36, 32, 255))
# mill with a chimney and lit windows
d.rectangle((110, 600, 380, 790), fill=(10, 36, 32, 255))
d.rectangle((330, 520, 362, 610), fill=(10, 36, 32, 255))
for x in range(140, 360, 52):
    for y in (630, 700):
        d.rectangle((x, y, x + 24, y + 30), fill=(255, 206, 128, 255))
# a house on the lane
d.polygon([(660, 760), (760, 690), (860, 760)], fill=(189, 101, 31, 255))
d.rectangle((680, 760, 840, 850), fill=(250, 247, 233, 255))
d.rectangle((748, 790, 774, 850), fill=(189, 101, 31, 255))
mask = Image.new("L", (S, S), 0)
ImageDraw.Draw(mask).rounded_rectangle((0, 0, S - 1, S - 1), radius=210, fill=255)
img.putalpha(mask)
out = ROOT / "docs/brand"
out.mkdir(parents=True, exist_ok=True)
img.save(out / "icon.png")
ico = ROOT / "src/OpenGoffstown/Build/Windows/Application.ico"
ico.parent.mkdir(parents=True, exist_ok=True)
img.save(ico, sizes=[(256, 256), (128, 128), (64, 64), (48, 48), (32, 32), (16, 16)])
print("wrote", out / "icon.png", ico)
