"""Run via Unreal PythonScript with the private Fab Split Studios motorcycle download and
assets-private/splitbike/export (made by blender/scripts/split_bike.py) present."""
import os
from pathlib import Path
import unreal as u

root = Path(__file__).resolve().parent.parent
exp = root/"assets-private/splitbike/export"
tex_dir = Path(os.environ["LOCALAPPDATA"])/"com.epicgames.eglv2/FabLibrary/Face Layers Blender Add-on 3d Model motorcycle-bd53d2dc/face-layers-blender-add-on-3d-model-motorcycle/textures"
dest = "/Game/OpenGoffstown/PrivateSplitBike"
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

mat = tools.create_asset("M_SplitBike", dest, u.Material, u.MaterialFactoryNew())
chans = [("Base_color", 2048, "RGB", u.MaterialProperty.MP_BASE_COLOR, u.MaterialSamplerType.SAMPLERTYPE_COLOR),
         ("Normal_OpenGL", 2048, "RGB", u.MaterialProperty.MP_NORMAL, u.MaterialSamplerType.SAMPLERTYPE_NORMAL),
         ("Roughness", 1024, "R", u.MaterialProperty.MP_ROUGHNESS, u.MaterialSamplerType.SAMPLERTYPE_MASKS),
         ("Metallic", 1024, "R", u.MaterialProperty.MP_METALLIC, u.MaterialSamplerType.SAMPLERTYPE_MASKS),
         ("AO", 1024, "R", u.MaterialProperty.MP_AMBIENT_OCCLUSION, u.MaterialSamplerType.SAMPLERTYPE_MASKS)]
for i, (ch, size, pin, prop, sampler) in enumerate(chans):
    tex = load_file(tex_dir/(ch+".png"), "T_SplitBike_"+ch)
    tex.set_editor_property("max_texture_size", size)
    if i:
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_NORMALMAP if i == 1 else u.TextureCompressionSettings.TC_MASKS)
    if i == 1:
        tex.set_editor_property("flip_green_channel", True)
    assets.save_loaded_asset(tex)
    node = lib.create_material_expression(mat, u.MaterialExpressionTextureSample, -400, i*300)
    node.texture = tex
    node.sampler_type = sampler
    lib.connect_material_property(node, pin, prop)
lib.recompile_material(mat)
assets.save_loaded_asset(mat)

for name, nanite in (("SplitBike_Body", True), ("SplitBike_WheelF", False), ("SplitBike_WheelR", False)):
    opts = u.FbxImportUI()
    opts.import_materials = opts.import_textures = opts.import_as_skeletal = False
    opts.static_mesh_import_data.set_editor_property("combine_meshes", True)
    opts.static_mesh_import_data.set_editor_property("auto_generate_collision", False)
    mesh = load_file(exp/(name+".fbx"), "SM_"+name, opts)
    for slot in range(len(mesh.get_editor_property("static_materials"))):
        mesh.set_material(slot, mat)
    mesh.set_editor_property("nanite_settings", u.MeshNaniteSettings(enabled=nanite))
    assets.save_loaded_asset(mesh, False)
    u.log("SplitBike %s bounds %s" % (name, mesh.get_bounding_box()))
u.log("SplitBike import complete")
