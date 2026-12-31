"""Import the Quixel Megascans "Mulch" (red) texture set, a local Fab download that is not redistributed, into
/Game/Utility/RedMulch, which is git-ignored. Run like import_stone_wall.py. The material maps by world position
(one repeat per 60 cm) so neighboring mulch tiles join."""
import os
import unreal as u

src = os.path.join(os.environ['LOCALAPPDATA'], 'com.epicgames.eglv2', 'FabLibrary', 'Mulch-74c01756', 'mulch_omsxpxp0_4k')
dest = '/Game/Utility/RedMulch'
tools = u.AssetToolsHelpers.get_asset_tools()
assets = u.EditorAssetLibrary
edit = u.MaterialEditingLibrary


def texture(kind, srgb):
    task = u.AssetImportTask()
    task.filename = os.path.join(src, 'Mulch_omsxpxp0_4K_%s.jpg' % kind)
    task.destination_path = dest
    task.destination_name = 'T_RedMulch_' + kind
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
path = dest + '/M_RedMulch'
mat = assets.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset('M_RedMulch', dest, u.Material, u.MaterialFactoryNew())
pos = edit.create_material_expression(mat, u.MaterialExpressionWorldPosition, -1100, 0)
xy = edit.create_material_expression(mat, u.MaterialExpressionComponentMask, -900, 0)
xy.set_editor_property('r', True)
xy.set_editor_property('g', True)
xy.set_editor_property('b', False)
scale = edit.create_material_expression(mat, u.MaterialExpressionConstant, -900, 150)
scale.set_editor_property('r', 1.0/60.0)
uv = edit.create_material_expression(mat, u.MaterialExpressionMultiply, -700, 0)
edit.connect_material_expressions(pos, '', xy, '')
edit.connect_material_expressions(xy, '', uv, 'A')
edit.connect_material_expressions(scale, '', uv, 'B')
for kind, prop, y, sampler, pin in (('BaseColor', u.MaterialProperty.MP_BASE_COLOR, -300, u.MaterialSamplerType.SAMPLERTYPE_COLOR, 'RGB'),
                                    ('Normal', u.MaterialProperty.MP_NORMAL, 0, u.MaterialSamplerType.SAMPLERTYPE_NORMAL, 'RGB'),
                                    ('Roughness', u.MaterialProperty.MP_ROUGHNESS, 300, u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, 'R')):
    node = edit.create_material_expression(mat, u.MaterialExpressionTextureSample, -500, y)
    node.set_editor_property('texture', tex[kind])
    node.set_editor_property('sampler_type', sampler)
    edit.connect_material_expressions(uv, '', node, 'UVs')
    if kind == 'BaseColor':
        # The scan is raspberry red; a warmer tint gives the red-brown of real bark mulch.
        tint = edit.create_material_expression(mat, u.MaterialExpressionConstant3Vector, -500, -500)
        tint.set_editor_property('constant', u.LinearColor(0.85, 0.75, 0.4, 1))
        mix = edit.create_material_expression(mat, u.MaterialExpressionMultiply, -250, -300)
        edit.connect_material_expressions(node, 'RGB', mix, 'A')
        edit.connect_material_expressions(tint, '', mix, 'B')
        edit.connect_material_property(mix, '', prop)
        continue
    edit.connect_material_property(node, pin, prop)
mat.set_editor_property('two_sided', True)
edit.recompile_material(mat)
assets.save_loaded_asset(mat, False)
print('MULCHCHECK saved')
