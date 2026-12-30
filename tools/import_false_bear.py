"""Run via Unreal PythonScript with the private Fab "False Bear" download and
assets-private/falsebear/export (made by blender/scripts/false_bear.py) present."""
import os
from pathlib import Path
import unreal as u

root = Path(__file__).resolve().parent.parent
fbx = root/"assets-private/falsebear/export/FalseBear.fbx"
tex_dir = Path(os.environ["LOCALAPPDATA"])/"com.epicgames.eglv2/FabLibrary/False Bear-a6ab151a/false-bear/textures"
dest = "/Game/OpenGoffstown/PrivateFalseBear"
tools = u.AssetToolsHelpers.get_asset_tools()
assets = u.EditorAssetLibrary
lib = u.MaterialEditingLibrary

def load_file(path, name, opts=None):
    if assets.does_asset_exist(dest+"/"+name):
        return assets.load_asset(dest+"/"+name)
    t = u.AssetImportTask()
    t.filename, t.destination_path, t.destination_name = str(path), dest, name
    t.automated = t.save = True
    if opts:
        t.options = opts
    tools.import_asset_tasks([t])
    return assets.load_asset(t.imported_object_paths[0])

mat = tools.create_asset("M_FalseBear", dest, u.Material, u.MaterialFactoryNew())
chans = [("BaseColor", "RGB", u.MaterialProperty.MP_BASE_COLOR, u.MaterialSamplerType.SAMPLERTYPE_COLOR),
         ("Normal", "RGB", u.MaterialProperty.MP_NORMAL, u.MaterialSamplerType.SAMPLERTYPE_NORMAL),
         ("Roughness", "R", u.MaterialProperty.MP_ROUGHNESS, u.MaterialSamplerType.SAMPLERTYPE_MASKS),
         ("Metallic", "R", u.MaterialProperty.MP_METALLIC, u.MaterialSamplerType.SAMPLERTYPE_MASKS),
         ("AO", "R", u.MaterialProperty.MP_AMBIENT_OCCLUSION, u.MaterialSamplerType.SAMPLERTYPE_MASKS)]
for i, (ch, pin, prop, sampler) in enumerate(chans):
    tex = load_file(tex_dir/("FalseBear_Body_"+ch+".png"), "T_FalseBear_"+ch)
    tex.set_editor_property("max_texture_size", 2048 if i < 2 else 1024)
    if i:
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_NORMALMAP if i == 1 else u.TextureCompressionSettings.TC_MASKS)
    assets.save_loaded_asset(tex)
    node = lib.create_material_expression(mat, u.MaterialExpressionTextureSample, -400, i*300)
    node.texture = tex
    node.sampler_type = sampler
    lib.connect_material_property(node, pin, prop)
mat.set_editor_property("used_with_skeletal_mesh", True)
lib.recompile_material(mat)
assets.save_loaded_asset(mat)

opts = u.FbxImportUI()
opts.import_mesh = True
opts.import_as_skeletal = True
opts.import_animations = True
opts.import_materials = opts.import_textures = False
opts.skeletal_mesh_import_data.set_editor_property("import_morph_targets", False)
opts.anim_sequence_import_data.set_editor_property("import_bone_tracks", True)
mesh = load_file(fbx, "SK_FalseBear", opts)
for name in assets.list_assets(dest):
    u.log("FalseBear asset " + name)
mesh = assets.load_asset(dest+"/SK_FalseBear")
# The material is applied to the mesh component in AGoffBear, so the slot needs no edit here.

# Glowing red eyes: an unlit material with a bright emissive colour, used on two small spheres in AGoffBear.
eye = tools.create_asset("M_BearEye", dest, u.Material, u.MaterialFactoryNew())
eye.set_editor_property("shading_model", u.MaterialShadingModel.MSM_UNLIT)
glow = lib.create_material_expression(eye, u.MaterialExpressionConstant3Vector, -300, 0)
glow.set_editor_property("constant", u.LinearColor(40.0, 0.25, 0.1, 1.0))
lib.connect_material_property(glow, "", u.MaterialProperty.MP_EMISSIVE_COLOR)
lib.recompile_material(eye)
assets.save_loaded_asset(eye)
u.log("FalseBear import complete")

# Grab loops share the bear's skeleton. Each FBX carries a copy of the mesh; only the animation is kept.
skeleton = assets.load_asset(dest+"/SK_FalseBear_Skeleton")
for clip in ("Grab1", "Grab2"):
    if assets.does_asset_exist(dest+"/SK_FalseBear_"+clip+"_Anim"): continue
    o = u.FbxImportUI()
    o.import_mesh = True
    o.import_as_skeletal = True
    o.import_animations = True
    o.import_materials = o.import_textures = False
    o.skeleton = skeleton
    load_file(root/("assets-private/falsebear/export/FalseBear_%s.fbx" % clip), "SK_FalseBear_"+clip, o)
    for name in assets.list_assets(dest):
        u.log("FalseBear asset " + name)
u.log("FalseBear grabs imported")
