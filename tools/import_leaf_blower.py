"""Run via Unreal PythonScript after blender/scripts/leaf_blower.py has written assets-private/leafblower."""
import unreal as u

src = "C:/_devGit/open-goffstown/assets-private/leafblower/"
dest = "/Game/OpenGoffstown/PrivateBlower"
tools = u.AssetToolsHelpers.get_asset_tools()
assets = u.EditorAssetLibrary
lib = u.MaterialEditingLibrary

def load_file(path, name, opts=None):
    if assets.does_asset_exist(dest+"/"+name):
        return assets.load_asset(dest+"/"+name)
    t = u.AssetImportTask()
    t.filename, t.destination_path, t.destination_name = path, dest, name
    t.automated = t.save = True
    if opts:
        t.options = opts
    tools.import_asset_tasks([t])
    return assets.load_asset(t.imported_object_paths[0])

tex = load_file(src+"LeafBlower_Color.png", "T_Blower_Color")
tex.set_editor_property("max_texture_size", 1024)
assets.save_loaded_asset(tex)
mat = tools.create_asset("M_Blower", dest, u.Material, u.MaterialFactoryNew())
node = lib.create_material_expression(mat, u.MaterialExpressionTextureSample, -400, 0)
node.texture = tex
lib.connect_material_property(node, "RGB", u.MaterialProperty.MP_BASE_COLOR)
rough = lib.create_material_expression(mat, u.MaterialExpressionConstant, -400, 300)
rough.set_editor_property("r", .55)
lib.connect_material_property(rough, "", u.MaterialProperty.MP_ROUGHNESS)
lib.recompile_material(mat)
assets.save_loaded_asset(mat)

opts = u.FbxImportUI()
opts.import_materials = opts.import_textures = opts.import_as_skeletal = False
opts.static_mesh_import_data.set_editor_property("combine_meshes", True)
opts.static_mesh_import_data.set_editor_property("auto_generate_collision", False)
mesh = load_file(src+"LeafBlower.fbx", "SM_Blower", opts)
for slot in range(len(mesh.get_editor_property("static_materials"))):
    mesh.set_material(slot, mat)
assets.save_loaded_asset(mesh, False)
u.log("Blower bounds "+str(mesh.get_bounding_box()))
u.log("Blower import complete")
