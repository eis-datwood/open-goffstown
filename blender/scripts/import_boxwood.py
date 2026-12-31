"""Import one Quixel Megascans Boxwood variant (a local Fab download, not redistributed) into /Game/Utility/Boxwood,
which is git-ignored. Run like import_stone_wall.py."""
import os
import unreal as u

src = os.path.join(os.environ['LOCALAPPDATA'], 'com.epicgames.eglv2', 'FabLibrary', 'Boxwood-ae90090d', 'boxwood_wfypfa3ha_high')
dest = '/Game/Utility/Boxwood'
tools = u.AssetToolsHelpers.get_asset_tools()
assets = u.EditorAssetLibrary
edit = u.MaterialEditingLibrary


def texture(kind, srgb):
    task = u.AssetImportTask()
    task.filename = os.path.join(src, 'Boxwood_wfypfa3ha_High_4K_%s.jpg' % kind)
    task.destination_path = dest
    task.destination_name = 'T_Box_' + kind
    task.automated = task.replace_existing = True
    tools.import_asset_tasks([task])
    tex = task.get_objects()[0]
    tex.set_editor_property('srgb', srgb)
    if kind == 'Normal':
        tex.set_editor_property('compression_settings', u.TextureCompressionSettings.TC_NORMALMAP)
    tex.set_editor_property('max_texture_size', 2048)
    assets.save_loaded_asset(tex, False)
    return tex


tex = {k: texture(k, k == 'BaseColor') for k in ('BaseColor', 'Normal', 'Roughness', 'Opacity')}
path = dest + '/M_Boxwood'
mat = assets.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset('M_Boxwood', dest, u.Material, u.MaterialFactoryNew())
mat.set_editor_property('blend_mode', u.BlendMode.BLEND_MASKED)
mat.set_editor_property('two_sided', True)
for prop, kind, y, sampler, pin in ((u.MaterialProperty.MP_BASE_COLOR, 'BaseColor', -450, u.MaterialSamplerType.SAMPLERTYPE_COLOR, 'RGB'),
                                    (u.MaterialProperty.MP_NORMAL, 'Normal', -150, u.MaterialSamplerType.SAMPLERTYPE_NORMAL, 'RGB'),
                                    (u.MaterialProperty.MP_ROUGHNESS, 'Roughness', 150, u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, 'R'),
                                    (u.MaterialProperty.MP_OPACITY_MASK, 'Opacity', 450, u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, 'R')):
    node = edit.create_material_expression(mat, u.MaterialExpressionTextureSample, -500, y)
    node.set_editor_property('texture', tex[kind])
    node.set_editor_property('sampler_type', sampler)
    edit.connect_material_property(node, pin, prop)
edit.recompile_material(mat)
assets.save_loaded_asset(mat, False)

task = u.AssetImportTask()
task.filename = os.path.join(src, 'Boxwood_wfypfa3ha_High_wfypfa3ha_VarD_LOD2.fbx')   # the clipped cube
task.destination_path = dest
task.destination_name = 'SM_Boxwood'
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
assets.save_loaded_asset(mesh, False)
print('BOXCHECK', mesh.get_bounding_box(), mesh.get_num_triangles(0))
