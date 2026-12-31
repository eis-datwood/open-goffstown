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

def export(name, parts, path):
    bpy.ops.object.select_all(action='DESELECT')
    for o in parts:
        o.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    joined = bpy.context.view_layer.objects.active
    joined.name = name
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bpy.ops.export_scene.fbx(filepath=str(path/(name + '.fbx')), use_selection=True, object_types={'MESH'},
                             axis_forward='-Y', axis_up='Z', use_mesh_modifiers=True, mesh_smooth_type='FACE',
                             use_tspace=True, bake_anim=False)
    return joined


# Street props (Prop_<kind>_*) go out one mesh per kind; the game places them on the terrain.
props = {}
for o in [o for o in bpy.data.objects if o.type == 'MESH' and o.name.startswith('Prop_')]:
    props.setdefault(o.name.split('_')[1], []).append(o)
mats = {}
for kind, items in props.items():
    joined = export('SM_Tibbetts' + kind, items, out)
    for m in joined.data.materials:
        s = m.node_tree.nodes['Principled BSDF']
        base = s.inputs['Base Color'].default_value
        mats[m.name] = [round(base[0], 4), round(base[1], 4), round(base[2], 4), round(s.inputs['Roughness'].default_value, 3)]
    print('PROP', kind, len(joined.data.polygons), 'faces')
parts = [o for o in bpy.data.objects if o.type == 'MESH' and not o.name.startswith('SM_Tibbetts')]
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
for m in house.data.materials:
    s = m.node_tree.nodes['Principled BSDF']
    base = s.inputs['Base Color'].default_value
    mats[m.name] = [round(base[0], 4), round(base[1], 4), round(base[2], 4), round(s.inputs['Roughness'].default_value, 3)]
(out/'materials.json').write_text(json.dumps(mats, indent=2, sort_keys=True))
bb = [house.matrix_world @ v.co for v in house.data.vertices]
print('EXPORTED', len(house.data.polygons), 'faces; x', min(v.x for v in bb), max(v.x for v in bb), 'y', min(v.y for v in bb), max(v.y for v in bb), 'z', min(v.z for v in bb), max(v.z for v in bb))
