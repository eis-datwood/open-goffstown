"""Build an Unreal retarget preview from the existing unarmed motion library."""

import unreal as ue


TOOLS = ue.AssetToolsHelpers.get_asset_tools()
ASSETS = ue.EditorAssetLibrary
DEST = "/Game/OpenGoffstown/Characters/Workshop"
SOURCE = "/Game/Characters/Mannequins"


def asset(name, asset_class, factory):
    path = f"{DEST}/{name}"
    if ASSETS.does_asset_exist(path):
        return ASSETS.load_asset(path)
    return TOOLS.create_asset(name, DEST, asset_class, factory())


def rig_for(mesh, name):
    rig = asset(name, ue.IKRigDefinition, ue.IKRigDefinitionFactory)
    controller = ue.IKRigController.get_controller(rig)
    if not controller.set_skeletal_mesh(mesh):
        raise RuntimeError(f"Could not set preview mesh for {name}")
    if not controller.apply_auto_generated_retarget_definition():
        raise RuntimeError(f"Could not characterize {name}")
    ASSETS.save_loaded_asset(rig, False)
    return rig


source = ASSETS.load_asset(f"{SOURCE}/Meshes/SKM_Manny_Simple")
target = ASSETS.load_asset(f"{DEST}/Player_Workshop")
if not source or not target:
    raise RuntimeError("Import Workshop and restore the mannequin assets before retargeting")

retargeter = asset("RTG_Manny_Workshop", ue.IKRetargeter, ue.IKRetargetFactory)
controller = ue.IKRetargeterController.get_controller(retargeter)
controller.set_ik_rig(ue.RetargetSourceOrTarget.SOURCE, rig_for(source, "IK_Manny_Source"))
controller.set_ik_rig(ue.RetargetSourceOrTarget.TARGET, rig_for(target, "IK_Workshop"))
controller.add_default_ops()
controller.auto_map_chains(ue.AutoMapChainType.EXACT, True)
controller.auto_align_all_bones(ue.RetargetSourceOrTarget.TARGET)
ASSETS.save_loaded_asset(retargeter, False)

motions = (
    "ABP_Unarmed",
    "MM_Idle",
    "Walk/MF_Unarmed_Walk_Fwd",
    "Jog/MF_Unarmed_Jog_Fwd",
    "Attack/MM_Attack_01",
    "Attack/MM_Attack_02",
)
inputs = ue.IKRetargetBatchOperationInputs()
inputs.assets_to_retarget = [ASSETS.find_asset_data(f"{SOURCE}/Anims/Unarmed/{name}") for name in motions]
inputs.source_mesh = source
inputs.target_mesh = target
inputs.ik_retarget_asset = retargeter
inputs.target_path = f"{DEST}/Motions"
inputs.prefix = "Workshop_"
inputs.overwrite_existing_files = True
results = ue.IKRetargetBatchOperation.run_batch_retarget(inputs)
if len(results) < len(motions):
    raise RuntimeError(f"Expected {len(motions)} motions, got {len(results)}")
for result in results:
    motion = result.get_asset()
    if isinstance(motion, ue.AnimSequence) and motion.get_play_length() <= 0:
        raise RuntimeError(f"Retarget produced an invalid sequence: {motion.get_path_name()}")
    if isinstance(motion, ue.AnimSequence) and motion.get_editor_property("skeleton") != target.get_editor_property("skeleton"):
        raise RuntimeError(f"Wrong skeleton on {motion.get_path_name()}")
    if isinstance(motion, ue.AnimSequence):
        # CharacterMovement owns displacement and collision. Keep the visual
        # root fixed even when played directly as a single-node sequence.
        # Unreal can lock only the top joint. Blender exports an armature
        # parent above the motion root, so strip both tracks and keep bind pose.
        tracks = ue.AnimationLibrary.get_animation_track_names(motion)
        for track in tracks:
            if str(track).lower() in {"playerrig", "root"}:
                ue.AnimationLibrary.remove_bone_animation(motion, track, False, True)
        motion.set_editor_property("enable_root_motion", False)
        motion.set_editor_property("root_motion_root_lock", ue.RootMotionRootLock.REF_POSE)
        motion.set_editor_property("force_root_lock", True)
    if not ASSETS.save_loaded_asset(motion, False):
        raise RuntimeError(f"Could not save {motion.get_path_name()}")
blueprint = ASSETS.load_asset(f"{DEST}/Motions/Workshop_ABP_Unarmed")
if not blueprint or not ASSETS.save_loaded_asset(blueprint, False):
    raise RuntimeError("Could not save the retargeted Workshop animation blueprint")
ue.log(f"WORKSHOP_RETARGET_OK motions={len(results)}")
