"""Export 1 Tibbetts Hill Rd for Unreal.
Run: blender -b blender/houses/1-tibbetts-hill-rd/house.blend -P blender/scripts/export_house_1_tibbetts.py

Joins the whole exterior into one static mesh, SM_House1_Tibbetts, in blender/exports/houses/1-tibbetts-hill-rd/,
plus materials.json (linear RGB, roughness per slot). The origin stays at the centre of the footprint on the
ground, the same frame the game uses for detailed houses (Colonials.inc): +X is the viewer's right, the front
faces the road. Export with Blender's default scale: the mesh arrives in centimetres.
"""
import bpy
import json
from pathlib import Path

repo = Path(bpy.data.filepath).resolve().parents[3]
out = repo/'blender/exports/houses/1-tibbetts-hill-rd'
out.mkdir(parents=True, exist_ok=True)

parts = [o for o in bpy.data.objects if o.type == 'MESH']
bpy.ops.object.select_all(action='DESELECT')
for o in parts:
    o.select_set(True)
bpy.context.view_layer.objects.active = parts[0]
bpy.ops.object.join()
house = bpy.context.view_layer.objects.active
house.name = 'SM_House1_Tibbetts'
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
house.location = (0, 0, 0)
bpy.ops.export_scene.fbx(filepath=str(out/'SM_House1_Tibbetts.fbx'), use_selection=True, object_types={'MESH'},
                         axis_forward='-Y', axis_up='Z', use_mesh_modifiers=True, mesh_smooth_type='FACE',
                         use_tspace=True, bake_anim=False)
mats = {}
for m in house.data.materials:
    s = m.node_tree.nodes['Principled BSDF']
    base = s.inputs['Base Color'].default_value
    mats[m.name] = [round(base[0], 4), round(base[1], 4), round(base[2], 4), round(s.inputs['Roughness'].default_value, 3)]
(out/'materials.json').write_text(json.dumps(mats, indent=2, sort_keys=True))
bb = [house.matrix_world @ v.co for v in house.data.vertices]
print('EXPORTED', len(house.data.polygons), 'faces; x', min(v.x for v in bb), max(v.x for v in bb), 'y', min(v.y for v in bb), max(v.y for v in bb), 'z', min(v.z for v in bb), max(v.z for v in bb))
