"""Run blender -b --factory-startup -P blender/scripts/q5.py. Dimensions below in cm, nose +X."""
import bpy
import bmesh
import json
from contextlib import chdir
from tempfile import TemporaryDirectory
from math import cos, sin, pi, sqrt
from mathutils import Vector
from pathlib import Path

root = Path(__file__).resolve().parents[1]
src = root/'vehicles/q5'
out = root/'exports/vehicles/q5'
for folder in (src, out):
    folder.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'
# Linear RGB, metallic and roughness. Shared with the Unreal importer.
palette = json.loads((src/'paint.json').read_text())
mats = {}
for name,(r,g,b,m,t) in palette.items():
    mat = bpy.data.materials.new('Q5_'+name)
    mat.diffuse_color = (r,g,b,1)
    mat.metallic,mat.roughness = m,t
    mat.use_nodes = True
    shader = mat.node_tree.nodes.get('Principled BSDF')
    shader.inputs['Base Color'].default_value = mat.diffuse_color
    shader.inputs['Metallic'].default_value = m
    shader.inputs['Roughness'].default_value = t
    mats[name] = mat

parts = []
def finish(obj,mat,bevel=0):
    obj.data.materials.append(mats[mat])
    if bevel:
        mod = obj.modifiers.new('Edge','BEVEL')
        mod.width,mod.segments = bevel/100,3
        bpy.ops.object.modifier_apply(modifier=mod.name)
    parts.append(obj)

def box(c,d,mat='Silver',b=0,angle=0):
    bpy.ops.mesh.primitive_cube_add(size=1,location=Vector(c)/100)
    o=bpy.context.object
    o.dimensions=Vector(d)/100
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    o.rotation_euler.y=angle
    finish(o,mat,b)

def mesh(points,faces,mat,closed=True):
    data=bpy.data.meshes.new(mat)
    data.from_pydata([Vector(p)/100 for p in points],[],faces)
    if closed:
        bm=bmesh.new()
        bm.from_mesh(data)
        bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
        bm.to_mesh(data)
        bm.free()
    o=bpy.data.objects.new(mat,data)
    scene.collection.objects.link(o)
    parts.append(o)
    data.materials.append(mats[mat])

def loft(rings,mat):
    n=len(rings[0])
    faces=[list(range(n)),list(range((len(rings)-1)*n,len(rings)*n))]
    for i in range(0,(len(rings)-1)*n,n):
        for j in range(n):
            a,b=i+j,i+(j+1)%n
            faces.append([a,b,b+n,a+n])
    mesh(sum(rings,[]),faces,mat)

def line(points,r,mat='Chrome',loop=False):
    # Joined tubular trim with a consistent section through bends.
    pts=list(map(Vector,points))
    rings=[]
    axis=None
    for i,p in enumerate(pts):
        tangent=(pts[(i+1)%len(pts)]-pts[i-1] if loop else
                 pts[min(i+1,len(pts)-1)]-pts[max(i-1,0)]).normalized()
        if axis is None:
            axis=tangent.orthogonal()
        normal=tangent.cross(axis).normalized()
        axis=normal.cross(tangent).normalized()
        rings.append([p+r*(axis*cos(j*pi/5)+normal*sin(j*pi/5)) for j in range(10)])
    loft(rings+[rings[0]] if loop else rings,mat)
    smooth()

def smooth():
    for poly in parts[-1].data.polygons:
        poly.use_smooth=True

def panel(points,mat='Glass'):
    # Exterior-only glazing leaves the driver's view clear.
    mesh(points,[list(range(len(points)))],mat,False)

def collect(name):
    bpy.ops.object.select_all(action='DESELECT')
    for o in parts:
        o.select_set(True)
    bpy.context.view_layer.objects.active=parts[0]
    bpy.ops.object.join()
    o=bpy.context.object
    o.name=o.data.name=name
    bpy.ops.object.transform_apply(location=True,rotation=True,scale=True)
    if name == 'SM_Q5':
        # Fit bumper-to-bumper length without moving either axle or wheel arch.
        for vert in o.data.vertices:
            x=vert.co.x
            if abs(x)>1.9:
                vert.co.x=(1 if x>0 else -1)*(1.9+(abs(x)-1.9)*.932)
            if vert.co.z>1.09:
                vert.co.z+=.034*(vert.co.z-1.09)/.533
        o.data.update()
    bm=bmesh.new()
    bm.from_mesh(o.data)
    bmesh.ops.triangulate(bm,faces=list(bm.faces))
    bmesh.ops.delete(bm,geom=[f for f in bm.faces if f.calc_area()<1e-10],context='FACES')
    bm.to_mesh(o.data)
    bm.free()
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(island_margin=.002)
    bpy.ops.object.mode_set(mode='OBJECT')
    # Prevent degenerate UVs on thin trim viewed edge-on by smart projection.
    uv=o.data.uv_layers.active.data
    for poly in o.data.polygons:
        a,b,c=[uv[i] for i in poly.loop_indices]
        if abs((b.uv-a.uv).cross(c.uv-a.uv))<1e-11:
            a.uv,b.uv,c.uv=(0,0),(.001,0),(0,.001)
    o.data.calc_tangents()
    sharp=[poly.index for poly in o.data.polygons
           if any(o.data.loops[i].tangent.length<.01 for i in poly.loop_indices)]
    o.data.free_tangents()
    for index in sharp:
        o.data.polygons[index].use_smooth=False
    o.data.update()
    bpy.ops.export_scene.fbx(filepath=str(out/(name+'.fbx')),use_selection=True,
        axis_forward='-Y',axis_up='Z',use_mesh_modifiers=True,mesh_smooth_type='FACE',use_tspace=True,bake_anim=False)
    parts.clear()
    return o


# Body sections. Round the ends across the car and tuck both bumpers under.
axles=(-141,141)
def end_x(sign,y,z):
    return sign*(231-18*(abs(y)/89)**5-.0035*(z-60)**2)

def shoulder(x):
    return 109-.034*x-13*max(0,(x-100)/131)**2-3*max(0,(-x-209)/22)**2

rings=[]
for x in range(-231,232):
    d=min(abs(x-a) for a in axles)
    flare=max(0,1-(d/67)**2)**2
    w=92+2.5*flare-6*(max(0,abs(x)-190)/41)**2
    h=shoulder(x)
    low=36+sqrt(43**2-d**2) if d<=43 else 21+6*(max(0,abs(x)-185)/46)**2
    def station(y,z):
        offset=end_x(1,y,z)-231
        return (x+offset*(x/231)**9,y,z)
    # Sample the same beltline at every station, clipping only the lower
    # door section to the arch. This avoids stretching the crease over the tire.
    heights=[low+(h-16-low)*t for t in (0,.08,.18,.32,.48,.65,.82,1)]
    rise=max(0,(abs(x)-190)/41)
    side=[station(62,19+5*rise),station(63,low-2*rise),station(w-4,low-rise)]
    for z in heights:
        inset=max(0,1-(z-25)/59)
        side.append(station(w-1.8*inset-.8*sin(pi*inset),z))
    side.extend(station(y,z) for y,z in [
        (w+.4,h-12),(w+.35,h-11),(w,h-10),(w-.8,h-8),(w-2,h-5),
        (w-4,h-3),(w-7,h-1),(w-10,h),(w-17,h+.7),(w-26,h+1.4),
        (w-29,h+2),(w-34,h+1.6),(30,h+2.1)])
    rings.append(side+[(x,-y,z) for x,y,z in reversed(side)])
# Split the end caps into strips so the fenders round into the bumpers.
n=len(rings[0])
faces=[]
for j in range(len(rings)-1):
    for k in range(n):
        i=j*n+k
        b=j*n+(k+1)%n
        faces.append((i,b,b+n,i+n))
mesh([pt for ring in rings for pt in ring],faces,'Silver',False)
smooth()
# The outer shell runs along X. Close each end with a curved grid following
# the grille and lamp depth, leaving the crease around the bumper sharp.
for sign,ring in [(-1,rings[0]),(1,rings[-1])]:
    rows=[]
    for _,width,z in ring[:n//2]:
        rows.append([(end_x(sign,width*t/16,z),width*t/16,z) for t in range(-16,17)])
    faces=[]
    for j in range(len(rows)-1):
        for k in range(32):
            i=j*33+k
            faces.append([i,i+1,i+34,i+33][::sign])
    mesh(sum(rows,[]),faces,'Silver',False)
    smooth()

# Rounded cabin sections. Split off the glazing so the camera sees out.
# Height, front and rear limits, half-width, side glass limits.
sections=[
    (-2,96,-205,81,82,-166),(2,94,-204,82,81,-166),
    (4,91,-203,82,79,-165),(10,83,-198,81,71,-160),
    (18,71,-191,81,59,-153),(26,58,-182,78,46,-143),
    (32,48,-174,76,35,-133),(36,40,-168,74,26,-121),
    (39,32,-162,72,16,-105),(41,24,-156,70,4,-83),
    (43,13,-150,68,-10,-65),(45,-4,-140,64,-15,-60),
    (47,-30,-124,56,-40,-70),(48,-49,-109,39,-58,-88)]
def height(x,d):
    return 109-.034*x+d
for s in (-1,1):
    last=None
    cabin_start=len(parts)
    for d,f,r,w,u,v in sections:
        def pt(x,y):
            return (x,s*y,height(x,d))
        # Side, windshield and hatch all share their boundary vertices.
        side=[pt(f,w),pt(u,w),pt(v,w),pt(r,w)]
        front=[pt(f+5*(1-t*t),w*t) for t in [0,.25,.5,.75,.94,1]]
        rear=[pt(r-4*(1-t*t),w*t) for t in [1,.94,.75,.5,.25,0]]
        if last:
            for k,edge in enumerate([side,front,rear]):
                for j in range(len(edge)-1):
                    glass=(j==1 and 2<d<=41) if k==0 else (3<d<=43 and j!=(4 if k==1 else 0))
                    panel([last[k][j],last[k][j+1],edge[j+1],edge[j]][::s],
                          'Glass' if glass else 'Silver')
        last=[side,front,rear]
    panel((front+side[1:]+rear[1:])[::s],'Silver')
    # Weld shared samples for continuous reflections across the quarter panel.
    bpy.ops.object.select_all(action='DESELECT')
    for pane in parts[cabin_start:]:
        pane.select_set(True)
    bpy.context.view_layer.objects.active=parts[cabin_start]
    bpy.ops.object.join()
    parts[cabin_start:]=[bpy.context.object]
    bm=bmesh.new()
    bm.from_mesh(parts[-1].data)
    bmesh.ops.remove_doubles(bm,verts=list(bm.verts),dist=.0001)
    bm.to_mesh(parts[-1].data)
    bm.free()
    smooth()
    trim=[(u,s*(w+1.1),height(u,d)) for d,f,r,w,u,v in sections[1:10]]
    trim+=[(v,s*(w+1.1),height(v,d)) for d,f,r,w,u,v in reversed(sections[1:10])]
    line(trim,.95,'Chrome',True)
    for x,lean in [(-34,-6),(-119,26)]:
        pts=[(x+lean*d/40,s*(w+.35),height(x+lean*d/40,d)) for d,f,r,w,u,v in sections[1:10] if v<x+lean*d/40<u]
        line(pts,2.4,'Rubber')
    line([(12,s*60,154),(-8,s*60,157),(-41,s*60,159),(-95,s*60,161),(-133,s*60,159),(-153,s*60,156)],1.3)
    for a in axles:
        arc=[(a+44*cos(i*pi/48),s*(93+1.6*sin(i*pi/48)**2),36+44*sin(i*pi/48)) for i in range(49)]
        line([(a+44,s*92,23)]+arc+[(a-44,s*92,23)],1.4,'Graphite')
        line([(a+47*cos(i*pi/48),s*(93+1.6*sin(i*pi/48)**2),36+47*sin(i*pi/48)) for i in range(49)],1.05,'Silver')
    box((0,s*89,25),(191,7,10),'Silver',3)
    line([(-96,s*92,22),(96,s*92,22)],1,'Graphite')
    line([(-118,s*86,113),(-129,s*92,104),(-130,s*95,95),(-125,s*94,83),(-119,s*93,75)],.44,'Graphite')
    for x in (83,-34):
        line([(x,s*88,shoulder(x)-3),(x+1,s*92.5,shoulder(x)-12),
              (x+2,s*92.5,81),(max(-100,x+1),s*92,43),(max(-94,x),s*91,22)],.36,'Graphite')
    line([(-96,s*91.5,42),(0,s*90.5,36),(96,s*91.5,35)],.55,'Silver')
    for x in (-115,-14):
        z=87-.04*x
        box((x,s*(93 if x< -90 else 92),z),(17,2,6),'Graphite',.95)
        box((x,s*(95 if x< -90 else 94),z),(23,4,3.5),'Silver',1.6)
    line([(59,s*84,108),(52,s*97,115)],3,'Rubber')
    box((52,s*98,116),(14,19,7),'Rubber',3)
    box((52,s*98,120),(15,19,9),'Silver',4.4)
    box((45,s*98,119),(1,15,8),'Graphite',.45)

# Spoiler, wiper and driver-view interior.
box((-163,0,154),(26,143,5),'Silver',2.4,-.05)
box((-176,0,153),(1,59,1.6),'Red',.4)
line([(-208,0,120),(-207,35,122)],1,'Rubber')
box((69,0,105),(41,161,13),'Graphite',5)
for s in (-1,1):
    box((9,s*37,117),(17,48,48),'Leather',6,.14)
    box((4,s*37,141),(13,26,19),'Leather',5)
line([(44,37+17*cos(i*pi/20),116+17*sin(i*pi/20)) for i in range(40)],1.8,'Rubber',True)
box((44,37,116),(5,31,9),'Graphite',2)

# Fascia applique follows the curved surface at either end.
def face(sign,y,z,depth=1):
    return (end_x(sign,y,z)+sign*depth,y,z)

def patch(sign,coords,mat,depth=1):
    pts=[face(sign,y,z,depth) for y,z in coords]
    # Tessellate in the YZ plane before wrapping the face to the bumper.
    flat=[(0,y,z) for y,z in coords]
    loft([[(-sign*depth,y,z) for _,y,z in flat],flat],mat)
    data=parts[-1].data
    bm=bmesh.new()
    bm.from_mesh(data)
    bmesh.ops.triangulate(bm,faces=list(bm.faces))
    cuts=max(abs(max(z for y,z in coords)-min(z for y,z in coords)),
             max(y for y,z in coords)-min(y for y,z in coords))
    bmesh.ops.subdivide_edges(bm,edges=list(bm.edges),cuts=int(cuts/9),use_grid_fill=True)
    for v in bm.verts:
        v.co.x+=face(sign,v.co.y*100,v.co.z*100,depth)[0]/100
    bm.normal_update()
    bm.to_mesh(data)
    bm.free()
    return pts

def accent(sign,coords,r,mat='Chrome',depth=2):
    samples=[]
    for (a,b),(c,d) in zip(coords,coords[1:]):
        count=1+int(max(abs(c-a),abs(d-b))/6)
        samples.extend(face(sign,a+(c-a)*i/count,b+(d-b)*i/count,depth) for i in range(count))
    line(samples+[face(sign,*coords[-1],depth)],r,mat)

grille=[(-40,85),(40,85),(47,73),(46,64),(40,37),(37,35),(-37,35),(-40,37),(-46,64),(-47,73)]
line(patch(1,grille,'Rubber',1.5),2.1,'Chrome',True)
for z in range(41,84,7):
    width=min(45,39+(z-35)*.21,41+(85-z)*.5)
    accent(1,[(-width,z),(0,z),(width,z)],1.3,'Graphite',2.5)
    accent(1,[(-width,z+.6),(0,z+.6),(width,z+.6)],.44,'Chrome',3.6)
for sign,z in [(1,73),(-1,100)]:
    for y in (-10.5,-3.5,3.5,10.5):
        line([face(sign,y+4.6*cos(i*pi/16),z+4.6*sin(i*pi/16),5 if sign==1 else 2)
              for i in range(32)],.78,'Chrome',True)
patch(1,[(-48,28),(-44,32),(44,32),(48,28)],'Rubber',1.6)
box((-232,0,77),(3,37,19),'Graphite',1.4)
for s in (-1,1):
    def shape(sign,coords,mat,depth=1):
        return patch(sign,[(s*y,z) for y,z in coords],mat,depth)
    def stroke(sign,coords,r,mat='Chrome',depth=2):
        accent(sign,[(s*y,z) for y,z in coords],r,mat,depth)
    # Headlamp contour, projector pair, running lights and lower intake.
    # Side return of the lens and the amber reflector behind it.
    outer=[(219,s*82,85),(204,s*91,89),(191,s*93,90),(199,s*94,78),(219,s*84,74)]
    loft([outer,[(x,s*(abs(y)-5),z) for x,y,z in outer]],'Graphite')
    line(outer[:3],.7,'LED')
    line(outer[2:],.85,'Chrome')
    box((197,s*90,70),(11,1,3),'Amber',.45)
    shape(1,[(43,85),(65,86),(81,87),(77,76),(72,73),(49,72)],'Graphite',2)
    for y in (56,67):
        shape(1,[(y-4,82),(y+4,82),(y+3,76),(y-3,76)],'Chrome',3)
        shape(1,[(y-3,81),(y+3,81),(y+2,77),(y-2,77)],'Glass',3.6)
    stroke(1,[(46,84),(66,85),(79,86),(75,77),(71,75),(50,74),(46,84)],.9,'LED',4)
    stroke(1,[(59,75),(63,84)],.95,'LED',4)

    shape(1,[(46,33),(54,54),(76,55),(81,36),(76,33)],'Rubber',1.6)
    for z in (36,42,49):
        stroke(1,[(46+(z-33)*.38,z),(64,z),(78,z+.4)],.55,'Chrome',2.5)
    stroke(1,[(0,25),(43,25),(70,26),(80,29)],1.3)
    # Segmented rear lamps, bumper strip and paired outlet.
    tail=[(30,91),(37,99),(64,101),(84,102),(79,84),(67,85),(61,88),(32,88)]
    shape(-1,tail,'Ruby',2)
    lens=[(-218,s*84,101),(-201,s*93,102),(-194,s*94,102),(-205,s*92,86),(-218,s*84,85)]
    loft([lens,[(x,s*(abs(y)-5),z) for x,y,z in lens]],'Ruby')
    line(lens[2:4],1,'Red')
    for x,y in [(-209,89),(-205,91),(-201,92)]:
        line([(x,s*y,99),(x-3,s*(y-.7),94)],1.25,'Red')
    stroke(-1,[(32,90),(60,91),(70,88),(78,87)],1.25,'Red',3.4)
    for y in range(42,80,6):
        stroke(-1,[(y,94),(y+3,97+(y-42)/14)],1.15,'Red',2.8)
    shape(-1,[(39,50),(84,52),(80,46),(43,45)],'Ruby',4)
    stroke(-1,[(44,48),(62,49),(79,49)],.95,'Red',5.1)
    stroke(-1,[(0,60),(63,60),(70,62),(80,84)],.52,'Rubber')
    shape(-1,[(0,33),(54,35),(80,36),(76,26),(0,24)],'Graphite',3)
    line(shape(-1,[(44,33),(73,36),(76,34),(73,26),(48,26)],'Rubber',4.5),.95,'Chrome',True)
    stroke(-1,[(60,27),(61,34)],.8,'Chrome',5.4)
    stroke(-1,[(0,31),(44,32)],.62,'Chrome',4)
body=collect('SM_Q5')

# Closed annular sections keep the rim open between the five machined spokes.
def lathe(profile,mat):
    n=80
    pts=[(r*cos(i*2*pi/n),y,r*sin(i*2*pi/n)) for r,y in profile for i in range(n)]
    faces=[]
    for j in range(len(profile)):
        for i in range(n):
            a=j*n+i
            b=j*n+(i+1)%n
            faces.append((a,b,(b+n)%len(pts),(a+n)%len(pts)))
    mesh(pts,faces,mat)
    smooth()

lathe([(24,-11),(27,-12),(32,-11.8),(35,-10),(36,-8),(36,8),(35,10),(32,11.8),(27,12),(24,11)],'Rubber')
lathe([(24,-12),(24,12),(22.7,12),(22.7,-12)],'Graphite')
lathe([(18,-6),(18,6),(1,6),(1,-6)],'Graphite')
lathe([(16,-6.2),(16,6.2),(10,6.2),(10,-6.2)],'Silver')
for s in (-1,1):
    line([(23.5*cos(i*pi/40),12*s,23.5*sin(i*pi/40)) for i in range(80)],.55,'Chrome',True)
    for i in range(5):
        a=pi/2+i*2*pi/5
        def spoke(r,w,y):
            return (r*cos(a)-w*sin(a),s*y,r*sin(a)+w*cos(a))
        loft([[spoke(r,w,y) for w,y in [(-2.5,9),(2.5,9),(2.5,12),(-2.5,12)]] for r in (4,23.5)],'Chrome')
        for offset in (-1.15,1.15):
            line([spoke(5,offset,12),spoke(23,offset,12)],.84,'Graphite')
        line([spoke(4,0,12),spoke(4,0,13.5)],.78,'Rubber')
    line([(0,s*9,0),(0,s*13,0)],5.4,'Chrome')
    line([(0,s*13,0),(0,s*13.6,0)],3,'Graphite')
wheel=collect('SM_Q5Wheel')
for i,(x,y) in enumerate([(x,y) for x in axles for y in (-80,80)]):
    obj=wheel if not i else wheel.copy()
    if i:
        scene.collection.objects.link(obj)
    obj.location=(x/100,y/100,.36)
    obj.name='Wheel_'+str(i)
# Blender on Windows can resolve its thumbnail cache relative to the working
# directory when the user cache is unavailable. Keep incidental files temporary.
with TemporaryDirectory(prefix='q5-save-') as scratch, chdir(scratch):
    bpy.ops.wm.save_as_mainfile(filepath=str(src/'Q5.blend'))
