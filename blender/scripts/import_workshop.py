"""Import and check the Workshop skeletal preview in Unreal Editor."""

from pathlib import Path
import unreal as ue


source = Path(__file__).resolve().parents[1] / "exports/characters/Player_Workshop.fbx"
options = ue.FbxImportUI()
options.automated_import_should_detect_type = False
options.mesh_type_to_import = ue.FBXImportType.FBXIT_SKELETAL_MESH
options.import_as_skeletal = True
options.import_mesh = True
options.import_animations = False
options.import_materials = True
options.import_textures = False
options.create_physics_asset = False

task = ue.AssetImportTask()
task.filename = str(source)
task.destination_path = "/Game/OpenGoffstown/Characters/Workshop"
task.automated = True
task.replace_existing = True
task.options = options
ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

mesh = next((asset for asset in task.get_objects() if isinstance(asset, ue.SkeletalMesh)), None)
if mesh is None:
    raise RuntimeError("Workshop FBX did not import as a skeletal mesh")
bounds = mesh.get_bounds()
height = bounds.box_extent.z * 2
if not 165 <= height <= 200:
    raise RuntimeError(f"Unexpected Workshop height of {height:.2f} cm")
for asset in task.get_objects():
    if not ue.EditorAssetLibrary.save_loaded_asset(asset, False):
        raise RuntimeError(f"Could not save {asset.get_path_name()}")
ue.log(f"WORKSHOP_IMPORT_OK height={height:.2f} cm")
