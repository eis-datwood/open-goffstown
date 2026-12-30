"""Run via Unreal PythonScript with the private Fab "Metal Ladder" (Quixel Megascans) download present."""
import os
from pathlib import Path
import unreal as u

src = Path(os.environ["LOCALAPPDATA"])/"com.epicgames.eglv2/FabLibrary/Metal Ladder-9bc28fe9/metal_ladder_vgyidbkaw_mid"
stem = "Metal_Ladder_vgyidbkaw_Mid"
dest = "/Game/OpenGoffstown/PrivateLadder"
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

mat = tools.create_asset("M_Ladder", dest, u.Material, u.MaterialFactoryNew())
chans = [("BaseColor", "RGB", u.MaterialProperty.MP_BASE_COLOR, u.MaterialSamplerType.SAMPLERTYPE_COLOR),
         ("Normal", "RGB", u.MaterialProperty.MP_NORMAL, u.MaterialSamplerType.SAMPLERTYPE_NORMAL),
         ("Roughness", "R", u.MaterialProperty.MP_ROUGHNESS, u.MaterialSamplerType.SAMPLERTYPE_MASKS),
         ("Metalness", "R", u.MaterialProperty.MP_METALLIC, u.MaterialSamplerType.SAMPLERTYPE_MASKS),
         ("AO", "R", u.MaterialProperty.MP_AMBIENT_OCCLUSION, u.MaterialSamplerType.SAMPLERTYPE_MASKS)]
for i, (ch, pin, prop, sampler) in enumerate(chans):
    tex = load_file(src/(stem+"_2K_"+ch+".jpg"), "T_Ladder_"+ch)
    tex.set_editor_property("max_texture_size", 1024)
    if i:
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_NORMALMAP if i == 1 else u.TextureCompressionSettings.TC_MASKS)
    assets.save_loaded_asset(tex)
    node = lib.create_material_expression(mat, u.MaterialExpressionTextureSample, -400, i*300)
    node.texture = tex
    node.sampler_type = sampler
    lib.connect_material_property(node, pin, prop)
lib.recompile_material(mat)
assets.save_loaded_asset(mat)

opts = u.FbxImportUI()
opts.import_materials = opts.import_textures = opts.import_as_skeletal = False
opts.static_mesh_import_data.set_editor_property("combine_meshes", True)
opts.static_mesh_import_data.set_editor_property("auto_generate_collision", False)
mesh = load_file(src/(stem+".fbx"), "SM_Ladder", opts)
for slot in range(len(mesh.get_editor_property("static_materials"))):
    mesh.set_material(slot, mat)
assets.save_loaded_asset(mesh, False)
u.log("Ladder bounds "+str(mesh.get_bounding_box()))
u.log("Ladder import complete")
