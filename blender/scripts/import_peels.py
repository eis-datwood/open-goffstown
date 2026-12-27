"""Import the original Peels outfit onto the shared Workshop skeleton."""

from pathlib import Path
import json
import unreal as ue


assets = ue.EditorAssetLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
edit = ue.MaterialEditingLibrary
folder = "/Game/OpenGoffstown/Characters/Peels"
palette = json.loads((Path(__file__).resolve().parents[1] / "characters/peels_palette.json").read_text())
skeleton = assets.load_asset("/Game/OpenGoffstown/Characters/Workshop/Player_Workshop_Skeleton")
if not skeleton:
    raise RuntimeError("Import the shared Workshop skeleton first")

options = ue.FbxImportUI()
options.automated_import_should_detect_type = False
options.mesh_type_to_import = ue.FBXImportType.FBXIT_SKELETAL_MESH
options.import_as_skeletal = options.import_mesh = True
options.import_materials = False
options.import_textures = options.import_animations = options.create_physics_asset = False
options.skeleton = skeleton
task = ue.AssetImportTask()
task.filename = str(Path(__file__).resolve().parents[1] / "exports/characters/Player_Peels.fbx")
task.destination_path = folder
task.automated = task.replace_existing = True
task.options = options
tools.import_asset_tasks([task])
mesh = next((asset for asset in task.get_objects() if isinstance(asset, ue.SkeletalMesh)), None)
if not mesh or mesh.get_editor_property("skeleton") != skeleton:
    raise RuntimeError("Peels must import on the existing Workshop skeleton")
height = mesh.get_bounds().box_extent.z * 2
if not 175 <= height <= 195:
    raise RuntimeError(f"Unexpected Peels height of {height:.2f} cm")
# One atlas material for the whole outfit, driven by the baked Peels textures.
texture_folder = Path(__file__).resolve().parents[1] / "characters/textures"
textures = {}
for kind in ("BaseColor", "Roughness", "Normal"):
    job = ue.AssetImportTask()
    job.filename = str(texture_folder / f"Peels_{kind}.png")
    job.destination_path = folder
    job.destination_name = f"T_Peels_{kind}"
    job.automated = job.replace_existing = job.save = True
    tools.import_asset_tasks([job])
    tex = assets.load_asset(f"{folder}/T_Peels_{kind}")
    if not tex:
        raise RuntimeError(f"Could not import the {kind} texture")
    if kind == "BaseColor":
        tex.set_editor_property("srgb", True)
        tex.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_DEFAULT)
    elif kind == "Roughness":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_MASKS)
    else:
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_NORMALMAP)
    tex.set_editor_property("never_stream", True)   # the menu preview sits far from the camera
    textures[kind] = tex
    assets.save_loaded_asset(tex, False)

atlas_path = f"{folder}/M_Peels_Atlas"
if assets.does_asset_exist(atlas_path):
    assets.delete_asset(atlas_path)
atlas = tools.create_asset("M_Peels_Atlas", folder, ue.Material, ue.MaterialFactoryNew())
nodes = {}
for index, (kind, prop) in enumerate((("BaseColor", ue.MaterialProperty.MP_BASE_COLOR),
                                       ("Roughness", ue.MaterialProperty.MP_ROUGHNESS),
                                       ("Normal", ue.MaterialProperty.MP_NORMAL))):
    node = edit.create_material_expression(atlas, ue.MaterialExpressionTextureSample, -420, index * 280)
    node.set_editor_property("texture", textures[kind])
    node.set_editor_property("sampler_type", {"BaseColor": ue.MaterialSamplerType.SAMPLERTYPE_COLOR,
                                              "Roughness": ue.MaterialSamplerType.SAMPLERTYPE_MASKS,
                                              "Normal": ue.MaterialSamplerType.SAMPLERTYPE_NORMAL}[kind])
    output = "R" if kind == "Roughness" else "RGB"
    if not edit.connect_material_property(node, output, prop):
        raise RuntimeError(f"Could not connect {kind}")
edit.set_material_usage(atlas, ue.MaterialUsage.MATUSAGE_SKELETAL_MESH)
edit.recompile_material(atlas)
if not assets.save_loaded_asset(atlas, False):
    raise RuntimeError("Could not save M_Peels_Atlas")

assigned = []
for slot in mesh.get_editor_property("materials"):
    entry = ue.SkeletalMaterial()
    entry.set_editor_property("material_interface", atlas)
    entry.set_editor_property("material_slot_name", slot.get_editor_property("material_slot_name"))
    assigned.append(entry)
mesh.set_editor_property("materials",assigned)
for asset in task.get_objects():
    if not assets.save_loaded_asset(asset, False):
        raise RuntimeError(f"Could not save {asset.get_path_name()}")
ue.log(f"PEELS_IMPORT_OK height={height:.2f} cm")
