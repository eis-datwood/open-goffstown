"""Prepare the "Face Layers ... motorcycle" model (Fab, Split Studios, CC BY) for the game.

Third-party art stays out of Git. This script is the record of how it was made.
Input:  the Fab download's source FBX (see FAB below).
Output: assets-private/splitbike/export/{SplitBike_Body,SplitBike_WheelF,SplitBike_WheelR}.fbx and splitbike.json
Run:    blender -b -P blender/scripts/split_bike.py
The model is one mesh made of 109 loose pieces. Each wheel is the set of pieces centered on its
axle (tire, rim, disc, glow ring), so wheels can spin. Brake calipers are not round, so they stay
with the fork on the body.
"""
import json, math
from pathlib import Path
import bpy, bmesh
from mathutils import Matrix, Vector

ROOT = Path(__file__).resolve().parent.parent.parent
FAB = Path.home()/"AppData/Local/com.epicgames.eglv2/FabLibrary/Face Layers Blender Add-on 3d Model motorcycle-bd53d2dc/face-layers-blender-add-on-3d-model-motorcycle"
SRC = FAB/"source/motorcycle_sketchfab.fbx"
OUT = ROOT/"assets-private/splitbike/export"
OUT.mkdir(parents=True, exist_ok=True)
TIRE_RADIUS_M = 0.31   # a real sport-bike tire; the model is scaled to match

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=str(SRC))
bike = bpy.data.objects["motor"]
bpy.context.view_layer.objects.active = bike
bike.select_set(True)
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

bm = bmesh.new()
bm.from_mesh(bike.data)
bm.faces.ensure_lookup_table()

# Loose pieces: faces connected through shared edges.
seen, pieces = set(), []
for f in bm.faces:
    if f.index in seen:
        continue
    stack, comp = [f], []
    seen.add(f.index)
    while stack:
        cur = stack.pop()
        comp.append(cur)
        for e in cur.edges:
            for g in e.link_faces:
                if g.index not in seen:
                    seen.add(g.index)
                    stack.append(g)
    pieces.append(comp)


def bounds(faces):
    vs = [v.co for f in faces for v in f.verts]
    lo = Vector([min(v[i] for v in vs) for i in range(3)])
    hi = Vector([max(v[i] for v in vs) for i in range(3)])
    return lo, hi


info = [(p, *bounds(p)) for p in pieces]
# The two tires are the biggest round pieces: about 1.33 across, 0.42 wide.
tires = sorted((i for i in info if abs((i[2].y-i[1].y)-(i[2].z-i[1].z)) < 0.02 and (i[2].y-i[1].y) > 1.2),
               key=lambda i: i[1].y)
assert len(tires) == 2, len(tires)
axle = {}
for k, (_, lo, hi) in zip("FR", tires):   # front is -Y in this model
    c = (lo+hi)/2
    axle[k] = Vector((0, c.y, c.z))
    print("TIRE", k, [round(x, 3) for x in c], "diameter", round(hi.y-lo.y, 3))
model_radius = (tires[0][2].y-tires[0][1].y)/2

wheel_faces = {"F": [], "R": []}
for faces, lo, hi in info:
    c = (lo+hi)/2
    size = hi-lo
    for k, a in axle.items():
        round_piece = abs(size.y-size.z) < 0.05 and size.y > 0.2
        if round_piece and math.hypot(c.y-a.y, c.z-a.z) < 0.06 and abs(c.x) < 0.3:
            wheel_faces[k] += faces
            break
print("WHEEL_TRIS", {k: sum(len(f.verts)-2 for f in v) for k, v in wheel_faces.items()})

objs = {}
for k, faces in wheel_faces.items():
    part = bmesh.new()
    for layer in bm.loops.layers.uv.values():
        part.loops.layers.uv.new(layer.name)
    mapping = {}
    for f in faces:
        vs = []
        for v in f.verts:
            if v.index not in mapping:
                mapping[v.index] = part.verts.new(v.co)
            vs.append(mapping[v.index])
        nf = part.faces.new(vs)
        nf.material_index = f.material_index
        for lp, src in zip(nf.loops, f.loops):
            for layer in bm.loops.layers.uv.values():
                lp[part.loops.layers.uv[layer.name]].uv = src[layer].uv
    mesh = bpy.data.meshes.new("SplitBike_Wheel"+k)
    part.to_mesh(mesh)
    part.free()
    for m in bike.data.materials:
        mesh.materials.append(m)
    mesh.transform(Matrix.Translation(-axle[k]))        # origin on the axle
    o = bpy.data.objects.new("SplitBike_Wheel"+k, mesh)
    bpy.context.scene.collection.objects.link(o)
    objs[k] = o
bmesh.ops.delete(bm, geom=[f for fs in wheel_faces.values() for f in fs], context='FACES')
bm.to_mesh(bike.data)
bm.free()
bike.name = bike.data.name = "SplitBike_Body"
objs["B"] = bike

# Real size, origin on the ground midway between the axles, centered on the bike.
scale = TIRE_RADIUS_M/model_radius
ground = (axle["F"].z + axle["R"].z)/2 - model_radius
mid_y = (axle["F"].y + axle["R"].y)/2
body_shift = Matrix.Translation((0, -mid_y, -ground))
for k, o in objs.items():
    if k == "B":
        o.data.transform(Matrix.Scale(scale, 4) @ body_shift)
    else:
        o.data.transform(Matrix.Scale(scale, 4))
axles = {k: ((a.x)*scale, (a.y-mid_y)*scale, (a.z-ground)*scale) for k, a in axle.items()}
print("AXLES_M", axles, "SCALE", scale)

bpy.ops.object.select_all(action='DESELECT')


def unreal_cm(a):
    # The front is -Y here. Turn it to +X, then Unreal mirrors Y: forward +X, right +Y, up +Z.
    return [round(-a[1]*100, 2), round(-a[0]*100, 2), round(a[2]*100, 2)]


for name, o in (("SplitBike_Body", objs["B"]), ("SplitBike_WheelF", objs["F"]), ("SplitBike_WheelR", objs["R"])):
    o.select_set(True)
    bpy.context.view_layer.objects.active = o
    o.location = (0, 0, 0)
    o.data.transform(Matrix.Rotation(math.pi/2, 4, 'Z'))
    bpy.ops.export_scene.fbx(filepath=str(OUT/(name+".fbx")), use_selection=True, object_types={'MESH'},
                             axis_forward='-Y', axis_up='Z', mesh_smooth_type='FACE', add_leaf_bones=False)
    o.select_set(False)

(OUT/"splitbike.json").write_text(json.dumps({
    "radius_cm": round(TIRE_RADIUS_M*100, 2),
    "axle_front_cm": unreal_cm(axles["F"]), "axle_rear_cm": unreal_cm(axles["R"]),
    "note": "Unreal axes: +X forward, +Y right, +Z up. Origin on the ground midway between the axles. Wheel meshes are centered on their axles."}, indent=1))
print("DONE")
