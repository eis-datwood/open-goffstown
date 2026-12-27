"""Import authored clips onto Workshop's existing Unreal skeleton.

Use -ini:Engine:[ConsoleVariables]:Interchange.FeatureFlags.Import.FBX=0
with UnrealEditor-Cmd to preserve the animation-only FBX bind transforms.
"""
from pathlib import Path
import unreal as ue

root = "/Game/OpenGoffstown/Characters/Workshop"
exports = Path(__file__).resolve().parents[1] / "exports/characters"
assets = ue.EditorAssetLibrary
skeleton = assets.load_asset(f"{root}/Player_Workshop_Skeleton")
if not skeleton:
    raise RuntimeError("Import Workshop before importing its poses")

for name in ("Workshop_CrouchIdle", "Workshop_CrouchWalk", "Workshop_Seated", "Workshop_SeatedBuggy"):
    options = ue.FbxImportUI()
    options.automated_import_should_detect_type = False
    options.mesh_type_to_import = ue.FBXImportType.FBXIT_ANIMATION
    options.import_as_skeletal = True
    options.import_mesh = False
    options.import_animations = True
    options.skeleton = skeleton
    task = ue.AssetImportTask()
    task.filename = str(exports / f"{name}.fbx")
    task.destination_path = f"{root}/Motions"
    task.destination_name = name
    task.automated = task.replace_existing = True
    task.options = options
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    clip = next((item for item in task.get_objects() if isinstance(item, ue.AnimSequence)), None)
    if not clip or clip.get_play_length() <= 0 or clip.get_editor_property("skeleton") != skeleton:
        raise RuntimeError(f"Could not import {name} on the Workshop skeleton")
    clip.set_editor_property("enable_root_motion", False)
    clip.set_editor_property("force_root_lock", True)
    if not assets.save_loaded_asset(clip, False):
        raise RuntimeError(f"Could not save {name}")
    ue.log(f"WORKSHOP_POSE_OK {clip.get_path_name()} {clip.get_play_length():.3f}s")
