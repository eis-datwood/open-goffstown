"""Import the Quixel Megascans "Nordic Beach Boulder" (a local Fab download, not redistributed) into /Game/Utility/Boulder,
which is git-ignored. Run like import_stone_wall.py. It stands about 3 m wide, 2.2 m deep and 1.6 m high with its
pivot at the bottom; the game also stands it on its side for the tall boulder across from 1 Tibbetts Hill Rd."""
import glob
import os
import unreal as u

src = glob.glob(os.path.join(os.environ['LOCALAPPDATA'], 'com.epicgames.eglv2', 'FabLibrary', 'Nordic Beach Boulder-*', 'nordic_beach_boulder_vebhcduva_high'))[0]
dest = '/Game/Utility/Boulder'
tools = u.AssetToolsHelpers.get_asset_tools()
assets = u.EditorAssetLibrary
edit = u.MaterialEditingLibrary


def texture(kind, srgb):
    task = u.AssetImportTask()
    task.filename = os.path.join(src, 'Nordic_Beach_Boulder_vebhcduva_High_4K_%s.jpg' % kind)
    task.destination_path = dest
    task.destination_name = 'T_Boulder_' + kind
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
path = dest + '/M_Boulder'
mat = assets.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset('M_Boulder', dest, u.Material, u.MaterialFactoryNew())
edit.delete_all_material_expressions(mat)
for prop, kind, y, sampler, pin in ((u.MaterialProperty.MP_BASE_COLOR, 'BaseColor', -300, u.MaterialSamplerType.SAMPLERTYPE_COLOR, 'RGB'),
                                    (u.MaterialProperty.MP_NORMAL, 'Normal', 0, u.MaterialSamplerType.SAMPLERTYPE_NORMAL, 'RGB'),
                                    (u.MaterialProperty.MP_ROUGHNESS, 'Roughness', 300, u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, 'R')):
    node = edit.create_material_expression(mat, u.MaterialExpressionTextureSample, -500, y)
    node.set_editor_property('texture', tex[kind])
    node.set_editor_property('sampler_type', sampler)
    edit.connect_material_property(node, pin, prop)
edit.recompile_material(mat)
assets.save_loaded_asset(mat, False)

task = u.AssetImportTask()
task.filename = os.path.join(src, 'Nordic_Beach_Boulder_vebhcduva_High.fbx')
task.destination_path = dest
task.destination_name = 'SM_Boulder'
task.automated = task.replace_existing = True
opts = u.FbxImportUI()
opts.import_materials = opts.import_textures = opts.import_as_skeletal = False
opts.static_mesh_import_data.set_editor_property('combine_meshes', True)
opts.static_mesh_import_data.set_editor_property('auto_generate_collision', False)
opts.static_mesh_import_data.set_editor_property('generate_lightmap_u_vs', False)
task.options = opts
tools.import_asset_tasks([task])
mesh = task.get_objects()[0]
for index in range(len(mesh.get_editor_property('static_materials'))):
    mesh.set_material(index, mat)
nanite = mesh.get_editor_property('nanite_settings')
nanite.set_editor_property('enabled', False)
mesh.set_editor_property('nanite_settings', nanite)
mesh.get_editor_property('body_setup').set_editor_property('collision_trace_flag', u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
assets.save_loaded_asset(mesh, False)
print('BOULDERCHECK', mesh.get_bounding_box(), mesh.get_num_triangles(0))
