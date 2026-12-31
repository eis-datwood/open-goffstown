"""Cut the Megascans "Japanese Mossy Stone Wall" scan (a local Fab download, not redistributed) into four 1.1 m
chunks so the game can lay them end to end around a curve. The chunks go to assets-private/stonewall-chunks, which is
git-ignored. Run: blender -b --factory-startup -P blender/scripts/slice_stone_wall.py
Each chunk is centred on x = 0 and keeps the scan's own ground level at z = 0 and its thickness centred on y = 0."""
import bpy
import bmesh
import os
from pathlib import Path

src = os.path.join(os.environ['LOCALAPPDATA'], 'com.epicgames.eglv2', 'FabLibrary', 'Japanese Mossy Stone Wall-63297cd5',
                   'japanese_mossy_stone_wall_ulldfgb_high', 'Japanese_Mossy_Stone_Wall_ulldfgb_High.fbx')
out = Path(__file__).resolve().parents[2]/'assets-private/stonewall-chunks'
out.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=src)
wall = [o for o in bpy.data.objects if o.type == 'MESH'][0]
bpy.context.view_layer.objects.active = wall
wall.select_set(True)
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
xs = [v.co.x for v in wall.data.vertices]
lo, hi = min(xs), max(xs)
count = 4
width = (hi - lo)/count
for k in range(count):
    bpy.ops.object.select_all(action='DESELECT')
    copy = wall.copy()
    copy.data = wall.data.copy()
    copy.name = f'SM_StoneWall_{k}'
    bpy.context.collection.objects.link(copy)
    bm = bmesh.new()
    bm.from_mesh(copy.data)
    x0, x1 = lo + k*width, lo + (k + 1)*width
    for plane, normal, inner in (((x0, 0, 0), (1, 0, 0), True), ((x1, 0, 0), (1, 0, 0), False)):
        geom = bm.verts[:] + bm.edges[:] + bm.faces[:]
        result = bmesh.ops.bisect_plane(bm, geom=geom, plane_co=plane, plane_no=normal,
                                        clear_inner=inner, clear_outer=not inner)
    for v in bm.verts:
        v.co.x -= (x0 + x1)/2
    bm.to_mesh(copy.data)
    bm.free()
    copy.select_set(True)
    bpy.context.view_layer.objects.active = copy
    bpy.ops.export_scene.fbx(filepath=str(out/f'SM_StoneWall_{k}.fbx'), use_selection=True, object_types={'MESH'},
                             axis_forward='-Y', axis_up='Z', mesh_smooth_type='FACE', bake_anim=False)
    print('CHUNK', k, len(copy.data.polygons), 'faces', round(width, 3), 'm')
