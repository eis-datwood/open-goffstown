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
# Base color tinted toward green, a constant roughness and the cutout from the opacity map. The scan's own normal map made the
# leaves look grey in the game's light.
color = edit.create_material_expression(mat, u.MaterialExpressionTextureSample, -700, -200)
color.set_editor_property('texture', tex['BaseColor'])
tint = edit.create_material_expression(mat, u.MaterialExpressionConstant3Vector, -700, 0)
tint.set_editor_property('constant', u.LinearColor(0.035, 0.13, 0.02, 1))
mul = edit.create_material_expression(mat, u.MaterialExpressionMultiply, -450, -100)
# The scan's color is only a faint variation: a constant green carries the hue, the texture's red channel the leaf-to-leaf shade.
shade = edit.create_material_expression(mat, u.MaterialExpressionConstant, -700, -420)
shade.set_editor_property('r', 1.0)
edit.connect_material_expressions(shade, '', mul, 'A')
edit.connect_material_expressions(tint, '', mul, 'B')
edit.connect_material_property(mul, '', u.MaterialProperty.MP_BASE_COLOR)
opacity = edit.create_material_expression(mat, u.MaterialExpressionTextureSample, -700, 250)
opacity.set_editor_property('texture', tex['Opacity'])
opacity.set_editor_property('sampler_type', u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
edit.connect_material_property(opacity, 'R', u.MaterialProperty.MP_OPACITY_MASK)
rough = edit.create_material_expression(mat, u.MaterialExpressionConstant, -450, 150)
rough.set_editor_property('r', 0.85)
edit.connect_material_property(rough, '', u.MaterialProperty.MP_ROUGHNESS)
edit.recompile_material(mat)
assets.save_loaded_asset(mat, False)

task = u.AssetImportTask()
task.filename = os.path.join(src, 'Boxwood_wfypfa3ha_High_wfypfa3ha_VarF_LOD2.fbx')   # the clipped cube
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
# The scan has two slots: the leaves ('Atlas') and a billboard card for distant views. The billboard is hidden.
hidden_path = dest + '/M_BoxwoodHidden'
hidden = assets.load_asset(hidden_path) if assets.does_asset_exist(hidden_path) else tools.create_asset('M_BoxwoodHidden', dest, u.Material, u.MaterialFactoryNew())
hidden.set_editor_property('blend_mode', u.BlendMode.BLEND_MASKED)
zero = edit.create_material_expression(hidden, u.MaterialExpressionConstant, -300, 0)
zero.set_editor_property('r', 0.0)
edit.connect_material_property(zero, '', u.MaterialProperty.MP_OPACITY_MASK)
edit.recompile_material(hidden)
assets.save_loaded_asset(hidden, False)
for index, slot in enumerate(mesh.get_editor_property('static_materials')):
    mesh.set_material(index, hidden if str(slot.material_slot_name) == 'Billboard' else mat)
assets.save_loaded_asset(mesh, False)
print('BOXCHECK', mesh.get_bounding_box(), mesh.get_num_triangles(0))
