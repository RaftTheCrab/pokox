"""Create Poko's four test animations on the R6 rig (30 fps).

Run: blender -b -P scripts/animate_poko.py

Actions: Poko_Idle, Poko_Walk, Poko_Run, Poko_Wave. Every pose is expressed as a
world-axis rotation converted into the bone's local space, so the clips do not
depend on bone roll.
"""
import math
import os

import bpy
from mathutils import Matrix, Vector

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BLEND = os.path.join(ROOT, "Poko.blend")

bpy.ops.wm.open_mainfile(filepath=BLEND)
scene = bpy.context.scene
scene.render.fps = 30
arm = bpy.data.objects["Poko_Rig"]


def q(pb, rx=0.0, ry=0.0, rz=0.0):
    R = (Matrix.Rotation(math.radians(rz), 3, "Z")
         @ Matrix.Rotation(math.radians(ry), 3, "Y")
         @ Matrix.Rotation(math.radians(rx), 3, "X"))
    B = pb.bone.matrix_local.to_3x3()
    return (B.inverted() @ R @ B).to_quaternion()


def local_offset(pb, world):
    B = pb.bone.matrix_local.to_3x3()
    return B.inverted() @ Vector(world)


def clear_pose():
    for pb in arm.pose.bones:
        pb.rotation_quaternion = (1, 0, 0, 0)
        pb.location = (0, 0, 0)


def new_action(name):
    if arm.animation_data is None:
        arm.animation_data_create()
    act = bpy.data.actions.new(name)
    act.use_fake_user = True
    arm.animation_data.action = act
    if hasattr(arm.animation_data, "action_slot"):
        for slot in act.slots:
            arm.animation_data.action_slot = slot
            break
    return act


def key(frame, pose, torso_lift=0.0, root_lift=0.0):
    """pose: {bone: (rx, ry, rz)} in world-axis degrees."""
    clear_pose()
    for bone, rot in pose.items():
        pb = arm.pose.bones[bone]
        pb.rotation_quaternion = q(pb, *rot)
    if torso_lift:
        pb = arm.pose.bones["Torso"]
        pb.location = local_offset(pb, (0, 0, torso_lift))
    if root_lift:
        pb = arm.pose.bones["Root"]
        pb.location = local_offset(pb, (0, 0, root_lift))
    for pb in arm.pose.bones:
        pb.keyframe_insert("rotation_quaternion", frame=frame)
        pb.keyframe_insert("location", frame=frame)


def action_fcurves(act):
    out = []
    for layer in getattr(act, "layers", []):
        for strip in layer.strips:
            for bag in getattr(strip, "channelbags", []):
                out.extend(bag.fcurves)
    if not out and hasattr(act, "fcurves"):
        out = list(act.fcurves)
    return out


def finish(act, last):
    fcs = action_fcurves(act)
    for fc in fcs:
        for kp in fc.keyframe_points:
            kp.interpolation = "BEZIER"
    if hasattr(act, "use_frame_range"):
        act.use_frame_range = True
        act.frame_start = 0
        act.frame_end = last
    print(f"{act.name}: frames 0..{last} ({last / 30.0:.2f}s) fcurves={len(fcs)} "
          f"slots={len(getattr(act, 'slots', []))}")


# ------------------------------------------------------------------ Poko_Idle
act = new_action("Poko_Idle")
idle_a = {"ArmL": (0, -3, 0), "ArmR": (0, 3, 0), "Head": (0, 0, 0)}
idle_b = {"ArmL": (-2, -5, 0), "ArmR": (-2, 5, 0), "Head": (1.5, 0, 0)}
key(0, idle_a, torso_lift=0.0)
key(30, idle_b, torso_lift=-0.035)
key(60, idle_a, torso_lift=0.0)
finish(act, 60)

# ------------------------------------------------------------------ Poko_Walk
act = new_action("Poko_Walk")
step_a = {"LegL": (-26, 0, 0), "LegR": (24, 0, 0), "ArmL": (22, -2, 0), "ArmR": (-22, 2, 0),
          "Torso": (0, 0, -4), "Head": (0, 0, 3)}
step_b = {"LegL": (24, 0, 0), "LegR": (-26, 0, 0), "ArmL": (-22, -2, 0), "ArmR": (22, 2, 0),
          "Torso": (0, 0, 4), "Head": (0, 0, -3)}
pass_a = {"LegL": (-4, 0, 0), "LegR": (4, 0, 0), "ArmL": (2, -2, 0), "ArmR": (-2, 2, 0)}
pass_b = {"LegL": (4, 0, 0), "LegR": (-4, 0, 0), "ArmL": (-2, -2, 0), "ArmR": (2, 2, 0)}
key(0, step_a, torso_lift=-0.02)
key(8, pass_a, torso_lift=0.03)
key(15, step_b, torso_lift=-0.02)
key(23, pass_b, torso_lift=0.03)
key(30, step_a, torso_lift=-0.02)
finish(act, 30)

# ------------------------------------------------------------------- Poko_Run
act = new_action("Poko_Run")
run_a = {"LegL": (-48, 0, 0), "LegR": (44, 0, 0), "ArmL": (52, -4, 0), "ArmR": (-52, 4, 0),
         "Torso": (12, 0, -6), "Head": (-8, 0, 4)}
run_b = {"LegL": (44, 0, 0), "LegR": (-48, 0, 0), "ArmL": (-52, -4, 0), "ArmR": (52, 4, 0),
         "Torso": (12, 0, 6), "Head": (-8, 0, -4)}
run_mid = {"LegL": (-6, 0, 0), "LegR": (6, 0, 0), "ArmL": (10, -4, 0), "ArmR": (-10, 4, 0),
           "Torso": (12, 0, 0), "Head": (-8, 0, 0)}
key(0, run_a, torso_lift=-0.03)
key(5, run_mid, torso_lift=0.06)
key(10, run_b, torso_lift=-0.03)
key(15, run_mid, torso_lift=0.06)
key(20, run_a, torso_lift=-0.03)
finish(act, 20)

# ------------------------------------------------------------------ Poko_Wave
act = new_action("Poko_Wave")
up = {"ArmR": (0, 150, 0), "ArmL": (0, 4, 0), "Head": (0, -4, 6)}
wave_r = {"ArmR": (0, 150, -14), "ArmL": (0, 4, 0), "Head": (0, -4, 6)}
wave_l = {"ArmR": (0, 150, 14), "ArmL": (0, 4, 0), "Head": (0, -4, 6)}
down = {"ArmR": (0, 6, 0), "ArmL": (0, -4, 0), "Head": (0, 0, 0)}
key(0, down)
key(8, up)
key(16, wave_r)
key(24, wave_l)
key(32, wave_r)
key(40, up)
key(48, down)
finish(act, 48)

clear_pose()
arm.animation_data.action = bpy.data.actions["Poko_Idle"]
scene.frame_start = 0
scene.frame_end = 60
scene.frame_set(0)
bpy.ops.wm.save_as_mainfile(filepath=BLEND)
print("animations saved:", [a.name for a in bpy.data.actions])
