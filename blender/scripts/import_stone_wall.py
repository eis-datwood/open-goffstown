"""Import the Megascans "Japanese Mossy Stone Wall" (a local Fab download, not redistributed) into
/Game/Utility/StoneWall, which is git-ignored. Run in UnrealEditor-Cmd with PythonScriptPlugin and legacy FBX import:
UnrealEditor-Cmd.exe <uproject> -EnablePlugins=PythonScriptPlugin "-ini:Engine:[ConsoleVariables]:Interchange.FeatureFlags.Import.FBX=False" -run=pythonscript "-script=<abs path>" -unattended -nullrhi -nosound -nop4
"""
import os
import unreal as u

src = os.path.join(os.environ['LOCALAPPDATA'], 'com.epicgames.eglv2', 'FabLibrary', 'Japanese Mossy Stone Wall-63297cd5',
                   'japanese_mossy_stone_wall_ulldfgb_high')
dest = '/Game/Utility/StoneWall'
tools = u.AssetToolsHelpers.get_asset_tools()
assets = u.EditorAssetLibrary
edit = u.MaterialEditingLibrary


def texture(kind, srgb):
    task = u.AssetImportTask()
    task.filename = os.path.join(src, 'Japanese_Mossy_Stone_Wall_ulldfgb_High_4K_%s.jpg' % kind)
    task.destination_path = dest
    task.destination_name = 'T_Wall_' + kind
    task.automated = task.replace_existing = True
    tools.import_asset_tasks([task])
    tex = task.get_objects()[0]
    tex.set_editor_property('srgb', srgb)
    if kind == 'Normal':
        tex.set_editor_property('compression_settings', u.TextureCompressionSettings.TC_NORMALMAP)
    tex.set_editor_property('max_texture_size', 2048)
    assets.save_loaded_asset(tex, False)
    return tex


tex = {'BaseColor': texture('BaseColor', True), 'Normal': texture('Normal', False), 'Roughness': texture('Roughness', False)}
path = dest + '/M_StoneWall'
mat = assets.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset('M_StoneWall', dest, u.Material, u.MaterialFactoryNew())
for prop, kind, y, sampler in ((u.MaterialProperty.MP_BASE_COLOR, 'BaseColor', -300, u.MaterialSamplerType.SAMPLERTYPE_COLOR),
                               (u.MaterialProperty.MP_NORMAL, 'Normal', 0, u.MaterialSamplerType.SAMPLERTYPE_NORMAL),
                               (u.MaterialProperty.MP_ROUGHNESS, 'Roughness', 300, u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)):
    node = edit.create_material_expression(mat, u.MaterialExpressionTextureSample, -500, y)
    node.set_editor_property('texture', tex[kind])
    node.set_editor_property('sampler_type', sampler)
    edit.connect_material_property(node, 'RGB' if kind != 'Roughness' else 'R', prop)
mat.set_editor_property('two_sided', True)
edit.recompile_material(mat)
assets.save_loaded_asset(mat, False)

chunks = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'assets-private', 'stonewall-chunks')   # from slice_stone_wall.py
for k in range(4):
    task = u.AssetImportTask()
    task.filename = os.path.normpath(os.path.join(chunks, 'SM_StoneWall_%d.fbx' % k))
    task.destination_path = dest
    task.destination_name = 'SM_StoneWall_%d' % k
    task.automated = task.replace_existing = True
    opts = u.FbxImportUI()
    opts.import_materials = opts.import_textures = opts.import_as_skeletal = False
    opts.static_mesh_import_data.set_editor_property('combine_meshes', True)
    opts.static_mesh_import_data.set_editor_property('auto_generate_collision', False)
    opts.static_mesh_import_data.set_editor_property('generate_lightmap_u_vs', False)
    task.options = opts
    tools.import_asset_tasks([task])
    mesh = task.get_objects()[0]
    mesh.set_material(0, mat)
    nanite = mesh.get_editor_property('nanite_settings')
    nanite.set_editor_property('enabled', False)
    mesh.set_editor_property('nanite_settings', nanite)
    mesh.get_editor_property('body_setup').set_editor_property('collision_trace_flag', u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    assets.save_loaded_asset(mesh, False)
    print('WALLCHECK', k, mesh.get_bounding_box())
