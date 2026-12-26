"""Run blender -b --factory-startup -P blender/scripts/q5.py. Dimensions below in cm, nose +X."""
import bpy
import bmesh
import json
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

def line(points,r,mat='Chrome'):
    for p,q in zip(points,points[1:]):
        a,b=Vector(p),Vector(q)
        bpy.ops.mesh.primitive_cylinder_add(vertices=10,radius=r/100,depth=(b-a).length/100,location=(a+b)/200)
        o=bpy.context.object
        o.rotation_euler=(b-a).to_track_quat('Z','Y').to_euler()
        finish(o,mat)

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
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(island_margin=.002)
    bpy.ops.object.mode_set(mode='OBJECT')
    bpy.ops.export_scene.fbx(filepath=str(out/(name+'.fbx')),use_selection=True,
        axis_forward='-Y',axis_up='Z',use_mesh_modifiers=True,mesh_smooth_type='FACE',bake_anim=False)
    parts.clear()
    return o

# Shoulder and waist, including the four recessed wheel wells.
axles=(-141,141)
def profile(x):
    end=max(0,abs(x)-192)/41
    w=93.5-15*end**3
    h=105-max(0,x-72)*.095-6*end**2
    return w,h

stations=sorted(set(list(range(-230,231,5))+[a+i for a in axles for i in (-46,-45,-44,44,45,46)]))
rings=[]
for x in stations:
    w,h=profile(x)
    dx=min(abs(x-a) for a in axles)
    z=36+sqrt(45**2-dx**2) if dx<=45 else 21
    side=[(x,65,20),(x,65,z),(x,w-3,z),(x,w,z+3),(x,w,h-10),(x,w-2,h-5),(x,w-7,h),(x,w-20,h+1)]
    rings.append(side+[(x,-y,z) for x,y,z in reversed(side)])
loft(rings,'Silver')
# Roof, windscreen, hatch and cabin
loft([[(x,-w,z),(x,-w+5,z+4),(x,0,z+5),(x,w-5,z+4),(x,w,z),(x,w-2,z-2),(x,2-w,z-2)]
      for x,w,z in [(-199,72,147),(-173,76,154),(-90,77,158),(-10,76,157),(23,72,152)]],'Silver')
panel([(91,-84,101),(91,84,101),(23,72,152),(23,-72,152)])
panel([(-224,83,100),(-224,-83,100),(-184,-72,151),(-184,72,151)])
box((-189,0,153),(27,147,5),'Silver',2,-.08)
box((-202,0,152),(2,68,2),'Red',.7)
box((67,0,101),(42,163,14),'Graphite',5)
box((49,36,109),(20,48,12),'Rubber',4)
box((-112,0,112),(33,144,37),'Leather',7)
for s in (-1,1):
    for a in axles:
        arc=[(a+45*cos(i*pi/24),s*92,36+45*sin(i*pi/24)) for i in range(25)]
        line([(a+45,s*92,22)]+arc+[(a-45,s*92,22)],2.3,'Graphite')
    box((0,s*91,24),(191,5,10),'Graphite',2)
    box((0,s*94,26),(181,1,2),'Chrome',.4)
    line([(-170,s*62,156),(-153,s*62,162),(-80,s*62,165),(1,s*62,162),(13,s*62,156)],1.6)
    window=[(88,85,101),(-125,86,107),(-174,82,112),(-147,74,145),(-120,73,150),(18,72,150)]
    pts=[(x,s*y,z) for x,y,z in window]
    panel(pts[::s])
    line(pts+[pts[0]],1.7)
    line([(91,s*85,99),(23,s*72,152)],3.8,'Silver')
    line([(-162,s*74,149),(-120,s*74,153),(-30,s*74,154),(20,s*73,152)],3.5,'Silver')
    line([(-173,s*82,111),(-126,s*87,106),(81,s*86,101)],1.25)
    for x in (-117,-25):
        line([(x,s*86,105),(x-4,s*73,152)],4,'Rubber')
    pillar=[(-224,83,100),(-184,72,151),(-120,73,153),(-147,74,145),(-174,82,112),(-125,86,107),(-125,82,101)]
    panel([(x,s*y,z) for x,y,z in pillar][::s],'Silver')
    line([(-224,s*83,100),(-184,s*72,151)],4,'Silver')
    for x in (-23,72,-119):
        line([(x,s*91,101),(x,s*94,93),(x,s*94,79),(max(-88,x-3),s*94,34)],.45,'Graphite')
    for x in (-103,-6):
        box((x,s*94,91),(16,3,3),'Chrome',1)
    line([(59,s*85,104),(56,s*97,112)],2.6,'Rubber')
    box((54,s*98,114),(13,18,10),'Silver',4)
    box((47,s*98,114),(1,15,7),'Graphite',.4)
    box((12,s*37,112),(17,48,48),'Leather',6,.14)
    box((7,s*37,141),(13,26,19),'Leather',5)
    # Lights wrap around the corners.
    box((229,s*65,76),(7,40,15),'Graphite',3)
    line([(233,s*47,81),(233,s*70,81),(233,s*79,74),(233,s*83,74)],1.45,'LED')
    for y in (55,66):
        box((233,s*y,75),(2,8,6),'Chrome',.9)
    box((230,s*66,43),(5,34,19),'Rubber',2)
    for z in (38,44,50):
        box((233,s*66,z),(1,31,1),'Graphite')
    box((-230,s*61,88),(6,43,16),'Red',2)
    box((-218,s*84,88),(24,7,14),'Red',2)
    line([(-231,s*82,93),(-232,s*78,85),(-233,s*52,85),(-233,s*45,92)],1.2,'Chrome')
    line([(-231,s*40,79),(-231,s*56,53),(-231,s*56,45)],.5,'Graphite')
    line([(-232,s*78,39),(-232,s*40,39),(-232,0,39)],1,'Chrome')
    for z in (86,92):
        line([(-233,s*42,z),(-233,s*72,z),(-232,s*81,z+2)],1,'Red')
    box((-232,s*62,31),(3,31,9),'Chrome',1)
    box((-234,s*62,31),(1,27,6),'Rubber',.4)
    box((-231,s*68,46),(2,23,3),'Red',.8)
    line([(96,s*54,104),(190,s*49,95),(222,s*44,89)],.8,'Silver')
# Single-frame grille with horizontal blades
outline=[(-39,85),(39,85),(47,72),(40,37),(33,32),(-33,32),(-40,37),(-47,72)]
edge=[(233,y,z) for y,z in outline]
panel(edge[::-1],'Rubber')
line(edge+[edge[0]],1.9)
for z in range(39,84,6):
    box((233.5,0,z),(1,78,1.4),'Graphite')
    box((234,0,z+.5),(.5,78,.45),'Chrome')
for x,z in [(235,68),(-232,92)]:
    for y in (-12,-4,4,12):
        line([(x,y+5*cos(i*pi/10),z+5*sin(i*pi/10)) for i in range(21)],.77)
box((-231,0,64),(3,48,20),'Graphite',1)
box((-233,0,64),(1,31,15),'Chrome',.4)
box((-230,0,28),(4,169,13),'Graphite',1)
box((230,0,25),(4,164,7),'Graphite',1)
line([(-226,0,108),(-221,36,111)],1,'Rubber')
line([(40,36+18*cos(i*pi/16),115+18*sin(i*pi/16)) for i in range(33)],1.8,'Rubber')
box((40,36,115),(5,31,9),'Graphite',2)
body=collect('SM_Q5')
# Wheel centered at the local origin, axle along Y.
def wheel_section(profile,mat):
    rings=[[(r*cos(i*pi/32),y,r*sin(i*pi/32)) for i in range(64)] for r,y in profile]
    loft(rings,mat)
wheel_section([(24,-11),(32,-11.7),(35,-10),(36,-8),(36,8),(35,10),(32,11.7),(24,11)],'Rubber')
for s in (-1,1):
    wheel_section([(24,s*11.3),(23,s*12),(21.8,s*12)],'Graphite')
    wheel_section([(18,s*12.1),(18,s*12.3)],'Graphite')
    for i in range(5):
        a=i*2*pi/5
        for off in (-.16,.16):
            line([(5*cos(a),s*13,5*sin(a)),(22*cos(a+off),s*12,22*sin(a+off))],1.55)
    line([(22*cos(i*pi/32),s*12,22*sin(i*pi/32)) for i in range(65)],1)
    wheel_section([(6,s*13),(6,s*14)],'Chrome')
    wheel_section([(3.6,s*14),(3.6,s*14.4)],'Graphite')
wheel=collect('SM_Q5Wheel')
for i,(x,y) in enumerate([(x,y) for x in axles for y in (-80,80)]):
    obj=wheel if not i else wheel.copy()
    if i:
        scene.collection.objects.link(obj)
    obj.location=(x/100,y/100,.36)
    obj.name='Wheel_'+str(i)
bpy.ops.wm.save_as_mainfile(filepath=str(src/'Q5.blend'))
