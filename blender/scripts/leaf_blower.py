"""Prepares the leaf blower for Unreal: nozzle toward +X, origin at the grip, 85 cm long.
Run: blender -b -P blender/scripts/leaf_blower.py   (source FBX lives outside the repo)
Writes assets-private/leafblower/LeafBlower.fbx and LeafBlower_Color.png (git-ignored)."""
import bpy, math, os, mathutils
SRC = r"C:\_devGit\og-model-references\tools\leaf-blower\leav-blower.fbx"
OUT = r"C:\_devGit\open-goffstown\assets-private\leafblower"
GRIP = (0.64, 0.0, 0.16)   # handle grip in the source file (m), nozzle toward -X
LENGTH = 0.85
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=SRC)
ob = next(o for o in bpy.data.objects if o.type == 'MESH')
me = ob.data
ob.rotation_euler = (0, 0, 0)
# flip so the nozzle points +X, then put the grip at the origin
flip = mathutils.Matrix.Rotation(math.pi, 4, 'Z')
me.transform(mathutils.Matrix.Translation((-GRIP[0], 0, 0)))
me.transform(flip)
me.transform(mathutils.Matrix.Translation((0, 0, -GRIP[2])))
s = LENGTH / ob.dimensions.x
me.transform(mathutils.Matrix.Scale(s, 4))
me.update()
ob.name = "LeafBlower"
bb = [v.co for v in me.vertices]
print("BOUNDS", [round(min(v[i] for v in bb), 3) for i in range(3)], [round(max(v[i] for v in bb), 3) for i in range(3)])
mat = ob.data.materials[0]
img = next(n.image for n in mat.node_tree.nodes if n.type == 'TEX_IMAGE')
img.filepath_raw = os.path.join(OUT, "LeafBlower_Color.png"); img.file_format = 'PNG'
img.save()
for o in list(bpy.data.objects):
    o.select_set(o == ob)
bpy.context.view_layer.objects.active = ob
bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, "LeafBlower.fbx"), use_selection=True, axis_forward='-Y', axis_up='Z',
                         global_scale=1.0, apply_unit_scale=True, path_mode='COPY', embed_textures=False)
