"""Mountain View exterior in metres relative to the GIS campus control point."""
import numpy as np
import shapely as s
import town
from shapely.affinity import affine_transform

# Linear RGB bytes for the shared vertex-color material.
cream = (163,156,134)
white = (154,164,172)
sand = (108,55,28)
green = (7,30,23)
dark = (4,9,11)
roof = (28,32,27)
glass = (12,25,40)


def brick_texture(folder):
    """A 3.2 x 2.4 m repeating field with 16 stretchers and 32 courses."""
    rng = np.random.default_rng(2947)
    y,x = np.indices((1024,1024))
    row = y//32
    x = (x+32*(row%2))%1024
    shade = rng.normal(0,7,(32,16))[row,x//64]
    rgb = np.array([128,57,40])+shade[:,:,None]*[1,.65,.45]
    joint = np.minimum(x%64,y%32)
    rgb[joint<3] = [141,114,95]
    rgb[joint==0] *= .72
    rgb[joint==3] *= 1.13
    rgb += rng.normal(0,6,(1024,1024,1))
    tex = np.full((1024,1024,4),255,np.uint8)
    tex[:,:,:3] = rgb[:,:,::-1].clip(0,255)
    tex.tofile(folder/"SchoolBrick.bgra")


def build(file,folder,origin,footprint,batch,triangulate):
    brick_texture(folder)
    offset = np.array([town.east+1450-origin[0],origin[1]-town.north+1510])
    # Read the complete source ring before clipping so bays follow the same
    # spacing around the entrance even where the tile boundary cuts a pier.
    raw = town.raw/folder.name
    school = dict(town.features(17,town.east+1450,town.north-1510,raw))[2947]
    points = np.array(school.exterior.coords)
    if len(points)!=50 or np.linalg.norm(points[29]-[-19.41,86.46])>.1:
        raise ValueError("Check Mountain View facade edge assignments against the updated town survey")
    local = affine_transform(footprint,[.01,0,0,.01,*(-offset)])
    groups = {"Mountain View brick":([],[]),"Mountain View roof":([],[]),
              "Mountain View detail":([],[])}
    brick = (65,14,7)

    def add(vertices,color,group="Mountain View detail"):
        tris,colors = groups[group]
        for i in range(1,len(vertices)-1):
            tris.append([vertices[0],vertices[i],vertices[i+1]])
            colors.append(color)

    # The closed envelope is the collision surface. Do not cap the shared seam.
    for tri in triangulate(local):
        add([[*v,20.36] for v in tri],roof,"Mountain View roof")
    for part in s.get_parts(s.orient_polygons(local,exterior_cw=True)):
        ring = np.array(part.exterior.coords)
        for a,b in zip(ring,ring[1:]):
            if np.allclose([a[1],b[1]],2): continue
            add([[*a,8],[*b,8],[*b,20.36],[*a,20.36]],brick,"Mountain View brick")

    def frame(a,b):
        nonlocal u,n,start
        start = a
        u = (b-a)/np.linalg.norm(b-a)
        n = np.array([-u[1],u[0]])

    def pt(x,d,z):
        return [*(start+x*u+d*n),z]

    def box(x1,x2,d1,d2,z1,z2,color):
        # Clockwise outside for Unreal. Omit the concealed back face.
        a,b,c,d = [pt(x,t,z1) for x,t in [(x1,d1),(x2,d1),(x2,d2),(x1,d2)]]
        e,f,g,h = [pt(x,t,z2) for x,t in [(x1,d1),(x2,d1),(x2,d2),(x1,d2)]]
        for face in ((d,c,g,h),(a,d,h,e),(c,b,f,g),(e,h,g,f),(a,b,c,d)):
            add(face,color)

    def window(x,z,w,h,trim,blind=0,depth=.08):
        l,r = x-w/2,x+w/2
        box(l-.06,r+.06,0,depth,z-.06,z+h+.06,dark)
        box(l,r,depth,depth+.01,z,z+h,glass if z<16 else (26,45,68))
        if blind:
            box(l,r,depth+.01,depth+.02,z+h-blind,z+h,(88,101,114))
        for q in (l,x,r):
            box(q-.032,q+.032,depth,depth+.07,z,z+h,trim)
        for q in (z,z+h*.52,z+h):
            box(l-.04,r+.04,depth,depth+.08,q-.032,q+.032,trim)
        box(l-.1,r+.1,0,depth+.14,z-.1,z-.035,cream if trim==white else green)

    def door(x,z):
        box(x-1.18,x+1.18,0,.14,z,z+2.55,dark)
        for q in (x-.53,x+.53):
            box(q-.49,q+.49,.14,.19,z,z+2.41,green)
            box(q-.4,q+.4,.19,.22,z+.64,z+2.29,(21,38,48))
            box(q-.4,q+.4,.22,.26,z+1,z+1.06,white)
        box(x-1.35,x+1.35,.02,.95,z+2.57,z+2.74,green)

    def vent(x,z):
        box(x-.36,x+.36,.02,.09,z,z+.37,white)
        for q in range(5):
            box(x-.33,x+.33,.09,.12,z+.035+.065*q,z+.085+.065*q,(36,42,45))

    start=u=n=None
    for i,(a,b) in enumerate(zip(points,points[1:])):
        # Own each decorative span once, including spans crossing the seam.
        if abs((a[1]+b[1])/2+offset[1])>=504: continue
        length = np.linalg.norm(b-a)
        frame(a,b)
        if length<.6: continue
        box(0,length,-.02,.08,12.03,12.56,(42,40,38))
        gallery = 9<=i<=21
        if gallery:
            box(0,length,-.05,.56,15.36,16.62,green)
            box(-.12,length+.12,-.05,.83,19.86,20.48,green)
            box(-.12,length+.12,.77,.87,20.39,20.5,(43,74,55))
            count = max(1,round(length/2.1))
            pitch = length/count
            for j in range(count):
                window((j+.5)*pitch,16.7,pitch-.14,3,green,depth=.37)
            for j in range(max(1,round(length/4.3))):
                box(j*4.3-.22,j*4.3+.22,-.05,.63,12.2,16.64,brick)
            if i in (12,17,20): door(length*.5,12.31)
            elif length>2.3: window(length*.5,13.22,1.87,1.73,green)
            continue
        box(0,length,-.01,.065,16.8,16.98,sand)
        box(0,length,-.01,.18,20.22,20.39,cream)
        if i in (5,29):
            # Asymmetric end elevations with a blank masonry corner.
            for j in range(4):
                x = length*((.5-.13*j) if i==5 else (.51+.13*j))
                window(x,17.02,1.56,2.06,white,.53)
                if j>0: window(x,15.15,.65,.97,white)
            door(length*.5,12.39)
            for x in (length*.5-1.31,length*.5+1.31):
                box(x-.08,x+.08,.05,.24,14.55,14.8,white)
        elif i==1:
            for j in range(6):
                window(2.6+j*3.5,16.98,2.03,1.4,white,.26)
            vent(9,16.25)
            door(24,12.45)
        elif i==0:
            for x in (27,29.5,32,36,38.5):
                window(x,17.12,1.53,1.45,white)
            for x in (3,11,20): vent(x,19.36)
        elif i==41:
            door(5,16.18)
            box(2,8,.1,3.1,19.1,19.35,green)
            for x in (2.1,7.9): box(x-.08,x+.08,2.8,3,16,19.1,cream)
        elif i==4:
            for x in (8,10.9,15.8,18.7,26,29,36,39):
                window(x,17.02,1.86,1.93,white,.3)
                if x>25: window(x,13.35,1.86,1.58,white)
            for x in (5,8,11,14,17): window(x,13.8,1.12,.85,white)
            for x in (21,49): door(x,12.45)
            for x in (.3,24,53): box(x-.06,x+.06,.12,.25,12.4,20.3,white)
            vent(length*.47,19.55)
        elif length>7:
            bays=max(1,round(length/7.6))
            pitch=length/bays
            for j in range(bays):
                center=(j+.5)*pitch
                for k in (-1,1):
                    x=center+k*pitch*.195
                    w=min(2.03,pitch*.31)
                    window(x,17.02,w,2.23,white,.38+.21*((j+i)%4))
                    if i in (4,6,28,1) or (i==30 and j==0):
                        window(x,13.22,w,2.02,white,.17+.23*((j+2*i)%5))
                if j%2==0: vent(center,16.22)
                if i==28: vent(center,12.71)
        elif i in (37,44): door(length*.5,16.18)

    # Shallow gables on the two classroom wings. The middle section has a flat roof.
    for index,run in [(29,73.05),(5,54.0),(1,80.4)]:
        a,b = points[index:index+2]
        if abs(a[1]+offset[1])>=504: continue
        frame(a,b)
        w=np.linalg.norm(b-a)
        for d,reverse in [(0,False),(-run,True)]:
            end=[pt(0,d,20.36),pt(w,d,20.36),pt(w/2,d,22.65)]
            add(end[::-1] if reverse else end,brick,"Mountain View brick")
        for l,r,zl,zr in [(-.45,w/2,20.34,22.75),(w/2,w+.45,22.75,20.34)]:
            corners=[(l,.5,zl),(r,.5,zr),(r,-run-.3,zr),(l,-run-.3,zl)]
            add([pt(*v) for v in corners],roof,"Mountain View roof")
            for j in range(4):
                x,y,z=corners[j]
                X,Y,Z=corners[(j+1)%4]
                add([pt(x,y,z-.2),pt(X,Y,Z-.2),pt(X,Y,Z),pt(x,y,z)],cream)
            add([pt(x,y,z-.2) for x,y,z in reversed(corners)],cream)
        vent(w/2,21.27)
        for j in range(4):
            x=w*(.25 if j%2 else .74)
            d=-run*(.13+.22*j)
            box(x-.45,x+.45,d-.42,d+.42,21,22.05,dark)
            box(x-.55,x+.55,d-.52,d+.52,22.05,22.23,white)
        if index==1:
            box(6,7.35,-14,-13,21,23.28,brick)
            box(5.93,7.42,-14.07,-12.93,23.28,23.42,cream)
            for d in (-24,-28,-32):
                box(12,13,d-1,d,22,23.1,dark)
                box(11.9,13.1,d-1.1,d+.1,23.1,23.38,white)

    for label,(tris,colors) in groups.items():
        xyz=(np.asarray(tris)+[*offset,0])*100
        batch(file,label,xyz,colors,label!="Mountain View detail")
