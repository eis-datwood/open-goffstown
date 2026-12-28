"""Run via Unreal PythonScript with the private Fab Classic M4 download present."""
import os
from pathlib import Path
import unreal as u

src = Path(os.environ["LOCALAPPDATA"])/"com.epicgames.eglv2/FabLibrary/Classic M4-097e879f/classic-m4"
dest = "/Game/OpenGoffstown/PrivateM4"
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

opts = u.FbxImportUI()
opts.import_materials = opts.import_textures = opts.import_as_skeletal = False
opts.static_mesh_import_data.set_editor_property("combine_meshes",True)
opts.static_mesh_import_data.set_editor_property("auto_generate_collision",False)
mesh = load_file(src/"source/Classic M4.fbx","SM_ClassicM4",opts)
u.log("M4 bounds "+str(mesh.get_bounding_box()))
for slot, info in enumerate(mesh.get_editor_property("static_materials")):
    key = str(info.material_slot_name).lower()
    u.log("M4 slot "+key)
    name = "M_"+key
    mat = assets.load_asset(dest+"/"+name) if assets.does_asset_exist(dest+"/"+name) else tools.create_asset(name,dest,u.Material,u.MaterialFactoryNew())
    lib.delete_all_material_expressions(mat)
    for i, channel in enumerate(["Base_color","Normal_OpenGL","Roughness","Metallic"]):
        path = src/"textures"/(key+"_"+channel+".png")
        if not path.exists():
            continue
        tex = load_file(path,"T_"+path.stem)
        tex.set_editor_property("max_texture_size",1024 if key=="m4" else 512)
        if i:
            tex.set_editor_property("srgb",False)
            tex.set_editor_property("compression_settings",u.TextureCompressionSettings.TC_NORMALMAP if i==1 else u.TextureCompressionSettings.TC_MASKS)
        if i==1:
            tex.set_editor_property("flip_green_channel",True)
        assets.save_loaded_asset(tex)
        node = lib.create_material_expression(mat,u.MaterialExpressionTextureSample,-400,i*300)
        node.texture = tex
        node.sampler_type = [u.MaterialSamplerType.SAMPLERTYPE_COLOR,u.MaterialSamplerType.SAMPLERTYPE_NORMAL,u.MaterialSamplerType.SAMPLERTYPE_MASKS,u.MaterialSamplerType.SAMPLERTYPE_MASKS][i]
        lib.connect_material_property(node,"RGB" if i<2 else "R",[u.MaterialProperty.MP_BASE_COLOR,u.MaterialProperty.MP_NORMAL,u.MaterialProperty.MP_ROUGHNESS,u.MaterialProperty.MP_METALLIC][i])
    lib.recompile_material(mat)
    assets.save_loaded_asset(mat)
    mesh.set_material(slot,mat)
assets.save_loaded_asset(mesh,False)
u.log("M4 import complete")
