"""Check for actual animated joint motion in the generated Workshop sequences."""

import unreal as ue


ROOT = "/Game/OpenGoffstown/Characters/Workshop/Motions"
CHECKS = {
    "Workshop_MF_Unarmed_Walk_Fwd": ("thigh_l", "calf_r", "foot_l"),
    "Workshop_MF_Unarmed_Jog_Fwd": ("thigh_r", "calf_l", "foot_r"),
    "Workshop_MM_Attack_01": ("upperarm_r", "lowerarm_r"),
    "Workshop_MM_Attack_02": ("upperarm_r", "lowerarm_r"),
}


def components(transform):
    r = transform.rotation
    t = transform.translation
    return r.x, r.y, r.z, r.w, t.x, t.y, t.z


for name, bones in CHECKS.items():
    motion = ue.load_asset(f"{ROOT}/{name}")
    if not motion:
        raise RuntimeError(f"Missing motion {name}")
    duration = motion.get_play_length()
    if duration <= 0:
        raise RuntimeError(f"Empty motion {name}")
    for bone in bones:
        poses = [
            components(ue.AnimationLibrary.get_bone_pose_for_time(
                motion, bone, duration * frame / 16, False))
            for frame in range(17)
        ]
        if not any(max(abs(a - b) for a, b in zip(poses[0], pose)) > 0.005 for pose in poses[1:]):
            raise RuntimeError(f"No sampled motion for {name} on {bone}")
    ue.log(f"WORKSHOP_MOTION_OK {name} duration={duration:.3f}")
