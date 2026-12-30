"""Bake a deterministic pilot ground palette using slope and pavement distance."""
from pathlib import Path
import sys
import numpy as np
from PIL import Image

folder = Path(__file__).resolve().parent / "processed"/(sys.argv[sys.argv.index("--tile")+1] if "--tile" in sys.argv else "alene-lane")
dem = np.asarray(Image.open(folder/"AleneLane.png"), dtype=np.float32)/128
town = "--town" in sys.argv
distance = np.load(folder/("town-edge.npy" if town else "edge.npy"))
assert dem.shape == (1009,1009) and distance.shape == (2017,2017)
rng = np.random.default_rng(3045)


def resize(field):
    return np.asarray(Image.fromarray(field).resize((2048,2048), Image.Resampling.BILINEAR))


def variation(size):
    return resize(rng.standard_normal((size,size), dtype=np.float32))


def blend(low, high, field):
    t = np.clip((field-low)/(high-low), 0, 1)
    return t*t*(3-2*t)


dy,dx = np.gradient(dem)
slope = resize(np.hypot(dx,dy))
patch = variation(29)*0.6 + variation(132)*0.35 + variation(560)*0.2
grain = variation(2048)
rock = blend(0.32,0.7,slope+0.06*patch+0.025*grain)
verge = 1-blend(1.0,2.7,resize(distance)+0.28*patch+0.16*grain)
soil = np.maximum(verge,blend(0.95,1.8,patch+0.13*grain))
rock *= 1-verge
grass = blend(-1.2,1.2,patch)
light = 1+0.07*variation(75)+0.05*variation(460)+0.052*grain
pixels = np.full((2048,2048,4),255,dtype=np.uint8)
for channel,(green,dry,dirt,stone) in enumerate(zip(
        (53,77,38),(102,108,54),(114,92,67),(100,98,93))):
    c = green+(dry-green)*grass
    c += (dirt-c)*soil
    c += (stone-c)*rock
    pixels[:,:,2-channel] = np.clip(c*light,0,255)
pixels.tofile(folder/("TownGround.bgra" if town else "Ground.bgra"))
print("Cover >50% by area", {k:round(float((v>.5).mean())*100,2)
                              for k,v in dict(rock=rock,soil=soil,verge=verge).items()})
