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

FINGERS = [n for n in ("f_index","f_middle","f_ring","f_pinky","thumb")]
def legs_and_body(ph):
    s = math.sin(ph)
    knee = lambda p: max(0.0, math.sin(p + math.pi/2))
    put("thigh.L", R('X', -26*s));  put("thigh.R", R('X', 26*s))
    put("shin.L", R('X', 38*knee(ph + math.pi)));  put("shin.R", R('X', 38*knee(ph)))
    put("spine", R('X', 10) @ R('Z', 7*s))
    put("chest", R('X', 8) @ R('Z', -9*s))
    put("head", R('X', 14) @ R('Y', 5*math.sin(ph*2)))

def curl(side, amount):
    # Fingers close as amount goes 0 to 1; the arm points along +X for L and -X for R in the rest pose.
    sign = 1 if side == "L" else -1
    for stem in FINGERS:
        for j in ("01","02","03"):
            put(f"{stem}.{j}.{side}", R('Y', sign*amount*32))

def arms_walk(ph):
    s = math.sin(ph)
    put("upper_arm.L", R('X', 22*s) @ R('Z', -42) @ R('Y', 62))
    put("upper_arm.R", R('X', -22*s) @ R('Z', 42) @ R('Y', -62))
    put("forearm.L", R('Z', -28)); put("forearm.R", R('Z', 28))

def arms_grab1(ph):
    # Both arms out in front, sweeping together and closing the hands at the middle of each sweep.
    s = math.sin(ph); c = 0.5 + 0.5*math.sin(ph + math.pi/2)
    put("upper_arm.L", R('Z', -78 + 20*s) @ R('Y', -8 + 6*c))
    put("upper_arm.R", R('Z', 78 - 20*s) @ R('Y', 8 - 6*c))
    put("forearm.L", R('Z', -12 - 18*c)); put("forearm.R", R('Z', 12 + 18*c))
    curl("L", c); curl("R", c)

def arms_grab2(ph):
    # One arm after the other raised high and brought down in a clutching swipe.
    s = math.sin(ph); lift = max(0.0, s); lift2 = max(0.0, -s)
    put("upper_arm.L", R('Z', -70 + 10*lift) @ R('Y', -55*lift + 25*(1-lift)))
    put("upper_arm.R", R('Z', 70 - 10*lift2) @ R('Y', 55*lift2 - 25*(1-lift2)))
    put("forearm.L", R('Z', -35*lift)); put("forearm.R", R('Z', 35*lift2))
    curl("L", 1 - lift); curl("R", 1 - lift2)

ACTIONS = {"Walk": arms_walk, "Grab1": arms_grab1, "Grab2": arms_grab2}
made = {}
for name, arms in ACTIONS.items():
    rig.animation_data_clear()
    for pb in rig.pose.bones:
        pb.rotation_mode = 'QUATERNION'; pb.rotation_quaternion = (1, 0, 0, 0)
    for f in range(LEN + 1):
        cur = 1 + f
        ph = 2*math.pi*f/LEN
        legs_and_body(ph); arms(ph)
    act = rig.animation_data.action
    act.name = name
    act.use_fake_user = True
    made[name] = act
bpy.ops.object.mode_set(mode='OBJECT')

if os.environ.get("BEAR_PREVIEW"):
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_WORKBENCH'
    sc.render.resolution_x = sc.render.resolution_y = 600
    bpy.ops.object.camera_add(location=(-7, -5, 1.9), rotation=(math.radians(88), 0, math.radians(-54)))
    sc.camera = bpy.context.object
    for name in ('Grab1','Grab2'):
        rig.animation_data.action = made[name]
        for fr in (4, 10, 18):
            sc.frame_set(fr); sc.render.filepath = str(OUT/f"preview_{name}_{fr}.png"); bpy.ops.render.render(write_still=True)
else:
    bpy.ops.object.select_all(action='SELECT')
    for name, act in made.items():
        rig.animation_data_create(); rig.animation_data.action = act
        bpy.ops.export_scene.fbx(filepath=str(OUT/("FalseBear.fbx" if name == "Walk" else f"FalseBear_{name}.fbx")), use_selection=True,
            object_types={'MESH','ARMATURE'}, axis_forward='-Y', axis_up='Z', add_leaf_bones=False, bake_anim=True,
            bake_anim_use_all_bones=True, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False,
            bake_anim_simplify_factor=0.0, mesh_smooth_type='FACE')
        print("EXPORTED", name)
