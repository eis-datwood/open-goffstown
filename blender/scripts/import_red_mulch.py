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
edit.delete_all_material_expressions(mat)
mat.set_editor_property('two_sided', True)
row = [0]


def node(cls, x, y):
    return edit.create_material_expression(mat, cls, x, y)


def const(value, y):
    n = node(u.MaterialExpressionConstant, -1300, y)
    n.set_editor_property('r', value)
    return n


def mul(a, b, x, y, pa='', pb=''):
    m = node(u.MaterialExpressionMultiply, x, y)
    edit.connect_material_expressions(a, pa, m, 'A')
    edit.connect_material_expressions(b, pb, m, 'B')
    return m


world = node(u.MaterialExpressionWorldPosition, -1500, 0)
xy = node(u.MaterialExpressionComponentMask, -1400, 0)
xy.set_editor_property('r', True)
xy.set_editor_property('g', True)
xy.set_editor_property('b', False)
edit.connect_material_expressions(world, '', xy, '')


def sample(texture, per_cm, y, sampler):
    """A texture laid out by world position, one repeat per `per_cm` centimeters."""
    uv = mul(xy, const(1.0/per_cm, y + 100), -1100, y)
    t = node(u.MaterialExpressionTextureSample, -900, y)
    t.set_editor_property('texture', texture)
    t.set_editor_property('sampler_type', sampler)
    edit.connect_material_expressions(uv, '', t, 'UVs')
    return t


# Chunky structure from the Forest Mulch scan already in the project (as at 62 Alene Lane), at two scales so the repeat does
# not show, then warmed to red-brown. The red Megascans mulch blends in for its color variation.
forest = assets.load_asset('/Game/Utility/Mulch/T_Mulch_BaseColor')
forest_n = assets.load_asset('/Game/Utility/Mulch/T_Mulch_Normal')
fa = sample(forest, 100, -600, u.MaterialSamplerType.SAMPLERTYPE_COLOR)
fb = sample(forest, 37, -300, u.MaterialSamplerType.SAMPLERTYPE_COLOR)
fmix = node(u.MaterialExpressionLinearInterpolate, -650, -450)
edit.connect_material_expressions(fa, 'RGB', fmix, 'A')
edit.connect_material_expressions(fb, 'RGB', fmix, 'B')
half = const(0.5, -450)
edit.connect_material_expressions(half, '', fmix, 'Alpha')
warm = node(u.MaterialExpressionConstant3Vector, -650, -250)
warm.set_editor_property('constant', u.LinearColor(2.2, 0.85, 0.5, 1))
chunks = mul(fmix, warm, -450, -400)
red = sample(tex['BaseColor'], 150, 0, u.MaterialSamplerType.SAMPLERTYPE_COLOR)
tint = node(u.MaterialExpressionConstant3Vector, -650, 150)
tint.set_editor_property('constant', u.LinearColor(0.85, 0.75, 0.4, 1))
redtint = mul(red, tint, -450, 50, 'RGB', '')
final = node(u.MaterialExpressionLinearInterpolate, -250, -200)
edit.connect_material_expressions(chunks, '', final, 'A')
edit.connect_material_expressions(redtint, '', final, 'B')
edit.connect_material_expressions(const(0.35, 250), '', final, 'Alpha')
edit.connect_material_property(final, '', u.MaterialProperty.MP_BASE_COLOR)
normal = sample(forest_n, 100, 300, u.MaterialSamplerType.SAMPLERTYPE_NORMAL)
edit.connect_material_property(normal, 'RGB', u.MaterialProperty.MP_NORMAL)
edit.connect_material_property(const(0.95, 400), '', u.MaterialProperty.MP_ROUGHNESS)
edit.recompile_material(mat)
assets.save_loaded_asset(mat, False)
print('MULCHCHECK saved')
