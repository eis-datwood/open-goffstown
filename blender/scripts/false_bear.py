"""Rig-only prep for the private Fab "False Bear" (Cherryvania, CC BY): adds a looping walk and exports for Unreal.
Run: blender -b -P blender/scripts/false_bear.py  (needs the Fab download; the output stays in assets-private)."""
import bpy, math, os
from pathlib import Path
from mathutils import Matrix

FAB = Path(os.environ["LOCALAPPDATA"])/"com.epicgames.eglv2/FabLibrary/False Bear-a6ab151a/false-bear"
OUT = Path(r"C:/_devGit/open-goffstown/assets-private/falsebear/export")
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=str(FAB/"source/FalseBear.fbx"))
rig = bpy.data.objects["metarig"]
bpy.context.view_layer.objects.active = rig
bpy.ops.object.mode_set(mode='POSE')
FPS, LEN = 24, 24
bpy.context.scene.render.fps = FPS
bpy.context.scene.frame_start, bpy.context.scene.frame_end = 1, LEN + 1

def R(ax, deg): return Matrix.Rotation(math.radians(deg), 3, ax)
def put(name, world):
    pb = rig.pose.bones.get(name)
    if not pb: return
    rest = pb.bone.matrix_local.to_3x3()
    pb.rotation_mode = 'QUATERNION'
    pb.rotation_quaternion = (rest.inverted() @ world @ rest).to_quaternion()
    pb.keyframe_insert("rotation_quaternion", frame=cur)

for f in range(LEN + 1):
    cur = 1 + f
    ph = 2*math.pi*f/LEN
    s = math.sin(ph)
    knee = lambda p: max(0.0, math.sin(p + math.pi/2))
    put("thigh.L", R('X', -26*s));  put("thigh.R", R('X', 26*s))
    put("shin.L", R('X', 38*knee(ph + math.pi)));  put("shin.R", R('X', 38*knee(ph)))
    # Arms hang low and forward, swinging against the legs and reaching.
    put("upper_arm.L", R('X', 22*s) @ R('Z', -42) @ R('Y', 62))
    put("upper_arm.R", R('X', -22*s) @ R('Z', 42) @ R('Y', -62))
    put("forearm.L", R('Z', -28)); put("forearm.R", R('Z', 28))
    put("spine", R('X', 10) @ R('Z', 7*s))
    put("chest", R('X', 8) @ R('Z', -9*s))
    put("head", R('X', 14) @ R('Y', 5*math.sin(ph*2)))
bpy.ops.object.mode_set(mode='OBJECT')
act = rig.animation_data.action
act.name = "Walk"
for fc in act.fcurves if hasattr(act, "fcurves") else []:
    for kp in fc.keyframe_points: kp.interpolation = 'LINEAR'

if os.environ.get("BEAR_PREVIEW"):
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_WORKBENCH'
    sc.render.resolution_x = sc.render.resolution_y = 600
    bpy.ops.object.camera_add(location=(7, -6, 2.0), rotation=(math.radians(88), 0, math.radians(49)))
    sc.camera = bpy.context.object
    for fr in (1, 7, 13):
        sc.frame_set(fr); sc.render.filepath = str(OUT/f"preview{fr}.png"); bpy.ops.render.render(write_still=True)
else:
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.export_scene.fbx(filepath=str(OUT/"FalseBear.fbx"), use_selection=True, object_types={'MESH','ARMATURE'},
        axis_forward='-Y', axis_up='Z', add_leaf_bones=False, bake_anim=True, bake_anim_use_all_bones=True,
        bake_anim_simplify_factor=0.0, mesh_smooth_type='FACE')
    print("EXPORTED")
