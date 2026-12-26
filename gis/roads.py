"""Trace the 2025 NAIP crop. Pixel edges are 0.5 m apart, origin (200,640)."""
from pathlib import Path
import csv
import numpy as np
from PIL import Image
from houses import add_lots

folder = Path(__file__).resolve().parent / "processed/alene-lane"
terrain = (np.array(Image.open(folder / "AleneLane.png"), dtype=float)-32768)/128
# Measured visible pavement centers, interpolated beneath tree cover.
routes = {
    "Alene": [(110,94),(117,129),(136,217),(155,295),(178,381),(190,423),
              (205,491),(224,546),(248,604),(273,665),(288,721),(292,762),
              (293,802),(291,856),(288,908),(290,967),(300,1010),(319,1052),
              (344,1092),(369,1124),(387,1149)],
    "North": [(20,109),(67,100),(110,94),(153,81),(204,64),(253,49),(309,38)],
    "East": [(248,604),(300,602),(387,602),(491,601)],
}
# Signed distance from paved edge. Shared field avoids overlapping junction meshes.
edge = np.full((2017,2017), np.inf)
with (folder/"splines.csv").open("w",newline="") as f:
    writer = csv.writer(f)
    for name, points in routes.items():
        xy = np.array(points)-[200,640]
        for x,y in xy:
            writer.writerow([name,x*50,y*50,round(100*terrain[504+round(y/2),504+round(x/2)])])
        for a,b in zip(xy,xy[1:]):
            x,y = np.minimum(a,b)+1008-14
            r,s = np.maximum(a,b)+1008+15
            j,i = np.mgrid[y:s,x:r]-1008
            dx,dy = b-a
            t = np.clip(((i-a[0])*dx+(j-a[1])*dy)/(dx*dx+dy*dy),0,1)
            d = np.hypot(i-a[0]-dx*t,j-a[1]-dy*t)/2
            width = 4.0 if name == "North" else 3.65
            edge[y:s,x:r] = np.minimum(edge[y:s,x:r],d-width)

j,i = np.ogrid[-1008:1009,-1008:1009]
for x,y,radius in [(387,1149,12),(110,94,5.8),(248,604,5.4)]:
    edge = np.minimum(edge,np.hypot(i+200-x,j+640-y)/2-radius)

# Round junctions and the neck of the turnaround in the distance field.
add_lots(folder, terrain, edge)
edge = np.minimum(edge, 6)
for _ in range(6):
    for axis in (0, 1):
        edge = (np.roll(edge, 1, axis)+2*edge+np.roll(edge, -1, axis))/4

# Clip each triangle to the shoulder contour. Adjacent faces share the same
# crossing, including on diagonals. Snap near-endpoint cuts to avoid slivers.
from collections import Counter
np.save(folder/"edge.npy", edge.astype("float32"))
shoulder = 1.0
dist = edge - shoulder
dist[abs(dist) < 0.015] = 0
vertices = {}
faces = []
def vertex(x, y, offset):
    return vertices.setdefault((x, y, offset), len(vertices))

def clip(corners):
    polygon = []
    x, y = corners[-1]
    a = dist[y, x]
    for u, v in corners:
        b = dist[v, u]
        if a*b < 0:
            t = a/(a-b)
            polygon.append(vertex(round(x+t*(u-x), 6), round(y+t*(v-y), 6), shoulder))
        if b <= 0:
            polygon.append(vertex(u, v, edge[v, u]))
        x, y, a = u, v, b
    for k in range(2, len(polygon)):
        faces.append((polygon[0], polygon[k-1], polygon[k]))

for y,x in np.argwhere(dist < 0.72):
    clip(((x,y),(x,y+1),(x+1,y+1)))
    clip(((x,y),(x+1,y+1),(x+1,y)))

# A connected road with no interior holes has one boundary and Euler number 1.
uses = Counter(tuple(sorted((a,b))) for f in faces for a,b in zip(f, f[1:]+f[:1]))
boundary = [p for p,n in uses.items() if n == 1]
assert max(uses.values()) == 2 and len(vertices)-len(uses)+len(faces) == 1
assert set(Counter(v for pair in boundary for v in pair).values()) == {2}
points = list(vertices)
assert all(abs(points[v][2]-shoulder) <= 0.0151 for pair in boundary for v in pair)
for a,b,c in faces:
    x,y,_ = points[a]
    u,v,_ = points[b]
    r,s,_ = points[c]
    assert (u-x)*(s-y)-(v-y)*(r-x) < 0
print(len(faces), "triangles,", len(boundary), "boundary segments")
with (folder/"faces.csv").open("w",newline="") as f:
    csv.writer(f).writerows(faces)

rng = np.random.default_rng(3045)
with (folder/"pavement.csv").open("w",newline="") as f:
    writer = csv.writer(f)
    for x,y,offset in points:
        row,col = int(y/2),int(x/2)
        dx,dy = x/2-col,y/2-row
        a,b = terrain[row:row+2,col:col+2]
        height = (1-dy)*((1-dx)*a[0]+dx*a[1])+dy*((1-dx)*b[0]+dx*b[1])
        mix = np.clip(offset*2+0.5,0,1)
        # Unreal reads vertex color bytes as linear light. Convert the intended
        # sRGB shades before quantizing to keep sunlit asphalt dark.
        srgb = np.array([53,54,56]) + mix*np.array([71,58,40]) + rng.normal(0,3+6*mix)
        color = np.rint(255*((srgb/255+0.055)/1.055)**2.4).astype(int)
        writer.writerow([round((x-1008)*50,4),round((y-1008)*50,4),round(height*100),*color])

