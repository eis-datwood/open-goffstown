"""Blend each new ground texture into already baked north and west neighbors."""
from pathlib import Path
import numpy as np

root = Path(__file__).resolve().parent
def image(x,y):
    key = f"Tile_{x}_{y}" if x or y else "alene-lane"
    return root/"processed"/key/"TownGround.bgra"

def read(path):
    return np.fromfile(path,dtype=np.uint8).reshape(2048,2048,4)

import sys
for line in (root/"tiles.csv").read_text().splitlines()[int(sys.argv[1]) if len(sys.argv)>1 else 0:]:
    x,y = map(int,line.split(","))
    dest = image(x,y)
    pixels = read(dest)
    for source,edge,axis in [(image(x-1,y),pixels.transpose(1,0,2),1),(image(x,y-1),pixels,0)]:
        if not source.exists(): continue
        neighbor = read(source)
        if axis: neighbor = neighbor.transpose(1,0,2)
        for i in range(16):
            weight = (1-i/16)**2
            edge[i] = np.rint(edge[i]*(1-weight)+neighbor[-1-i]*weight)
    pixels.tofile(dest)
