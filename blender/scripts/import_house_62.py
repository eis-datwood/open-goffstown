"""Run in UnrealEditor-Cmd with PythonScriptPlugin and legacy FBX import enabled (see blender/houses/62-alene-lane/README.md)."""
from pathlib import Path
import json
import unreal as u

folder = Path(__file__).resolve().parent
src = folder.parent/'exports/houses/62-alene-lane'
dest = '/Game/OpenGoffstown/Buildings/62-alene-lane'
mat_dest = '/Game/OpenGoffstown/Materials/Architecture'
glass = '/Game/OpenGoffstown/Environment/Buildings/M_WindowGlass'
tools = u.AssetToolsHelpers.get_asset_tools()
assets = u.EditorAssetLibrary
edit = u.MaterialEditingLibrary
palette = json.loads((src/'materials.json').read_text())
materials = {}
GAIN = {'M_Roof_Shingle': 0.8, 'M_Shutter_Painted': 0.8, 'M_Foundation_Concrete': 0.7, 'M_Garage_Groove': 0.8}
for name, (r, g, b, rough) in palette.items():
    if name == 'M_Window_Glass':
        materials[name] = assets.load_asset(glass)
        continue
    path = mat_dest + '/' + name
    mat = assets.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(name, mat_dest, u.Material, u.MaterialFactoryNew())

    def constant(prop, cls, y):
        existing = edit.get_material_property_input_node(mat, prop)
        if existing:
            return existing
        node = edit.create_material_expression(mat, cls, -400, y)
        assert edit.connect_material_property(node, '', prop)
        return node
    color = constant(u.MaterialProperty.MP_BASE_COLOR, u.MaterialExpressionConstant3Vector, -250)
    # Blender's preview is lit softly. Unreal's sun and sky wash the same values out to white, so tone them down.
    gain = GAIN.get(name, 0.55)
    color.set_editor_property('constant', u.LinearColor(r * gain, g * gain, b * gain, 1))
    node = constant(u.MaterialProperty.MP_ROUGHNESS, u.MaterialExpressionConstant, 0)
    node.set_editor_property('r', rough)
    mat.set_editor_property('two_sided', name in ('M_Roof_Shingle', 'M_Wall_Interior', 'M_Ceiling_Painted'))
    edit.recompile_material(mat)
    assets.save_loaded_asset(mat, False)
    materials[name] = mat

DOORS = ('Door_Front', 'Door_Pantry', 'Door_HallCloset', 'Door_Basement', 'Door_Bath', 'Door_Garage_Basement', 'Door_Slider')
for name, collide in [('SM_House62', True)] + [('SM_House62_' + d, True) for d in DOORS] +[('SM_House62_Garage%d_S%d' % (d, k), True) for d in (1, 2) for k in range(4)]:
    task = u.AssetImportTask()
    task.filename = str(src/(name + '.fbx'))
    task.destination_path = dest
    task.automated = task.replace_existing = True
    opts = u.FbxImportUI()
    opts.import_materials = opts.import_textures = opts.import_as_skeletal = False
    data = opts.static_mesh_import_data
    data.set_editor_property('normal_import_method', u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS)
    data.set_editor_property('combine_meshes', True)
    data.set_editor_property('auto_generate_collision', False)
    data.set_editor_property('generate_lightmap_u_vs', False)
    task.options = opts
    tools.import_asset_tasks([task])
    mesh = task.get_objects()[0]
    bounds = mesh.get_bounding_box()
    slots = [str(m.material_slot_name) for m in mesh.get_editor_property('static_materials')]
    print('HOUSECHECK', name, bounds, slots)
    for index, slot in enumerate(slots):
        mesh.set_material(index, materials[slot])
    # Every material here is an opaque constant colour, so Nanite can take the whole mesh.
    nanite = mesh.get_editor_property('nanite_settings')
    # The big shell turns slim balusters into spikes under Nanite, so only the small meshes use it.
    nanite.set_editor_property('enabled', name != 'SM_House62')
    # Fine vertex precision: the automatic choice is too coarse for slim balusters on a shell this big (spikes).
    nanite.set_editor_property('position_precision', 4)
    mesh.set_editor_property('nanite_settings', nanite)
    body = mesh.get_editor_property('body_setup')
    body.set_editor_property('collision_trace_flag', u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE if collide else u.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    assert assets.save_loaded_asset(mesh, False)
