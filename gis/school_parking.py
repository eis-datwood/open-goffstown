"""Illustrative Mountain View paint. Dimensions in metres, clipped to lot 231."""
import shapely as s
from shapely.affinity import affine_transform

def markings(origin,lot):
    # Local axes follow the west edge. Leave two drive aisles and a pedestrian crossing.
    def stripe(a,b,width=.12):
        return s.LineString([a,b]).buffer(width/2,cap_style="flat")
    white,blue = [],[]
    for a,b in [(0.6,6),(12.9,18.3),(18.3,23.7),(30.6,36)]:
        for start,n in ([(46,17)] if a==30.6 else [(7,5),(32,22)]):
            for i in range(n+1):
                y = start+2.8*i
                white.append(stripe((a,y),(b,y)))
    for a,b in [(7,21),(32,93.6)]:
        white.append(stripe((18.3,a),(18.3,b)))
    for i in range(27):
        x = 23.9+i*.91
        white.append(s.box(x,25.3,x+.42,28.1))
    # Street reference shows a pair of left-turn lanes alongside the long island.
    white.append(stripe((44.7,29.5),(44.7,42)))
    for x in (43,46.35):
        for y in (35,46):
            curve = [(x,y+1.5),(x,y+.35),(x-.07,y+.07),(x-.25,y-.15),(x-.5,y-.25)]
            white.append(s.LineString(curve).buffer(.15,cap_style="flat"))
            white.append(s.Polygon([(x-1.27,y-.25),(x-.44,y-.82),(x-.44,y+.32)]))
    # Three marked spaces separated by white hatched access aisles.
    for y in (32,34.8,37.6,40.4,43.2,46):
        white.append(stripe((30.6,y),(36,y)))
    for i in range(6):
        x = 30.6+i*.75
        for y in (34.8,40.4):
            white.append(stripe((x,y),(x+1.35,y+2.8),.16))
    for y in (33.4,39,44.6):
        blue.append(s.box(31.5,y-1,33.5,y+1))
        white.extend([s.Point(32.63,y+.14).buffer(.45).boundary.buffer(.06),
                      s.Point(32.9,y-.51).buffer(.16),
                      s.LineString([(32.74,y-.31),(32.34,y-.19),(32.34,y+.36),
                                    (32.02,y+.52)]).buffer(.08)])
    # World origin in EPSG:26919. Convert to tile-local east/south centimetres.
    matrix = [98.02,-19.8,19.8,98.02,(292211.7-origin[0])*100,(origin[1]-4767053.8)*100]
    def project(shapes):
        return affine_transform(s.union_all(shapes),matrix).intersection(lot)
    bright = project(white)
    access = project(blue)
    if not access.is_empty:
        assert access.area > 119900, "Accessible bays clipped"
    yield "Stall paint",bright,(195,193,173)
    yield "Curb stripe",project([stripe((47.88,30),(47.88,90),.15)]),(192,144,38)
    yield "Access paint",access.difference(bright),(8,52,155)
    # Flush concrete border around mapped islands, excluding tile cuts.
    islands = [ring for p in s.get_parts(lot) if p.geom_type=="Polygon" for ring in p.interiors]
    edge = s.union_all(islands).buffer(24).intersection(lot)
    yield "Island edge",edge.difference(project(blue+white)),(115,109,98)
