"""Import 1 Tibbetts Hill Rd. Run in UnrealEditor-Cmd with PythonScriptPlugin and legacy FBX import enabled:
UnrealEditor-Cmd.exe <uproject> -EnablePlugins=PythonScriptPlugin "-ini:Engine:[ConsoleVariables]:Interchange.FeatureFlags.Import.FBX=False" -run=pythonscript "-script=<abs path to this file>" -unattended -nullrhi -nosound -nop4

Creates one material per slot in the house's own folder (suffix _Tibbetts) so the colors of other houses that share
the architecture material names are never changed.
"""
from pathlib import Path
import json
import unreal as u

folder = Path(__file__).resolve().parent
src = folder.parent/'exports/houses/1-tibbetts-hill-rd'
dest = '/Game/OpenGoffstown/Buildings/1-tibbetts-hill-rd'
mat_dest = dest + '/Materials'
glass = '/Game/OpenGoffstown/Environment/Buildings/M_WindowGlass'
tools = u.AssetToolsHelpers.get_asset_tools()
assets = u.EditorAssetLibrary
edit = u.MaterialEditingLibrary
palette = json.loads((src/'materials.json').read_text())
GAIN = {'M_Roof_Shingle': 0.8, 'M_Roof_Carport': 0.8, 'M_Shutter_Painted': 0.8, 'M_Foundation_Concrete': 0.7, 'M_Brick_Red': 0.8}
materials = {}
for name, (r, g, b, rough) in palette.items():
    if name == 'M_Window_Glass':
        materials[name] = assets.load_asset(glass)
        continue
    asset = name + '_Tibbetts'
    path = mat_dest + '/' + asset
    mat = assets.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(asset, mat_dest, u.Material, u.MaterialFactoryNew())

    def constant(prop, cls, y):
        existing = edit.get_material_property_input_node(mat, prop)
        if existing:
            return existing
        node = edit.create_material_expression(mat, cls, -400, y)
        assert edit.connect_material_property(node, '', prop)
        return node
    color = constant(u.MaterialProperty.MP_BASE_COLOR, u.MaterialExpressionConstant3Vector, -250)
    gain = GAIN.get(name, 0.55)          # Unreal's sun washes out Blender's preview values
    color.set_editor_property('constant', u.LinearColor(r*gain, g*gain, b*gain, 1))
    node = constant(u.MaterialProperty.MP_ROUGHNESS, u.MaterialExpressionConstant, 0)
    node.set_editor_property('r', rough)
    mat.set_editor_property('two_sided', True)
    edit.recompile_material(mat)
    assets.save_loaded_asset(mat, False)
    materials[name] = mat

# Red mulch: the project's Forest Mulch scan (brown) tinted red, laid out by world position so neighboring tiles join.
mulch_path = mat_dest + '/M_MulchRed'
mulch = assets.load_asset(mulch_path) if assets.does_asset_exist(mulch_path) else tools.create_asset('M_MulchRed', mat_dest, u.Material, u.MaterialFactoryNew())
if not edit.get_material_property_input_node(mulch, u.MaterialProperty.MP_BASE_COLOR):
    pos = edit.create_material_expression(mulch, u.MaterialExpressionWorldPosition, -1100, 0)
    xy = edit.create_material_expression(mulch, u.MaterialExpressionComponentMask, -900, 0)
    xy.set_editor_property('r', True)
    xy.set_editor_property('g', True)
    xy.set_editor_property('b', False)
    scale = edit.create_material_expression(mulch, u.MaterialExpressionConstant, -900, 150)
    scale.set_editor_property('r', 0.01)
    uv = edit.create_material_expression(mulch, u.MaterialExpressionMultiply, -700, 0)
    edit.connect_material_expressions(pos, '', xy, '')
    edit.connect_material_expressions(xy, '', uv, 'A')
    edit.connect_material_expressions(scale, '', uv, 'B')
    tex = edit.create_material_expression(mulch, u.MaterialExpressionTextureSample, -500, 0)
    tex.set_editor_property('texture', assets.load_asset('/Game/Utility/Mulch/T_Mulch_BaseColor'))
    edit.connect_material_expressions(uv, '', tex, 'UVs')
    tint = edit.create_material_expression(mulch, u.MaterialExpressionConstant3Vector, -500, 250)
    tint.set_editor_property('constant', u.LinearColor(2.4, 0.9, 0.6, 1))
    mix = edit.create_material_expression(mulch, u.MaterialExpressionMultiply, -250, 0)
    edit.connect_material_expressions(tex, 'RGB', mix, 'A')
    edit.connect_material_expressions(tint, '', mix, 'B')
    edit.connect_material_property(mix, '', u.MaterialProperty.MP_BASE_COLOR)
    rough = edit.create_material_expression(mulch, u.MaterialExpressionConstant, -250, 200)
    rough.set_editor_property('r', 0.95)
    edit.connect_material_property(rough, '', u.MaterialProperty.MP_ROUGHNESS)
    edit.recompile_material(mulch)
    assets.save_loaded_asset(mulch, False)

for name in ('SM_House1_Tibbetts', 'SM_TibbettsFence', 'SM_TibbettsHydrant', 'SM_TibbettsBollard', 'SM_TibbettsStop', 'SM_TibbettsMulch'):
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
    slots = [str(m.material_slot_name) for m in mesh.get_editor_property('static_materials')]
    print('HOUSECHECK', name, mesh.get_bounding_box(), slots)
    for index, slot in enumerate(slots):
        mesh.set_material(index, (mulch if name == 'SM_TibbettsMulch' else materials.get(slot) or materials['M_Siding_Vinyl']))   # an unused slot may lack a color
    nanite = mesh.get_editor_property('nanite_settings')
    nanite.set_editor_property('enabled', False)
    mesh.set_editor_property('nanite_settings', nanite)
    body = mesh.get_editor_property('body_setup')
    body.set_editor_property('collision_trace_flag', u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    assert assets.save_loaded_asset(mesh, False)
