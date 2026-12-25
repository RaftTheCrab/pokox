"""Render Poko's verification screenshots.

Run: blender -b -P scripts/render_views.py                 (all shots)
     blender -b -P scripts/render_views.py -- 01_front     (a subset)

Shots: six orthographic views, three-quarter, head close-up, rig rest /
arms-raised / walk poses with a bone overlay, material preview, UV layout.
"""
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BLEND = os.path.join(ROOT, "Poko.blend")
RENDERS = os.path.join(ROOT, "renders")
sys.path.insert(0, os.path.join(ROOT, "scripts"))
ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []

bpy.ops.wm.open_mainfile(filepath=BLEND)
scene = bpy.context.scene
# The blend keeps the joined export duplicate next to the editable parts; every
# shot is of the parts, so keep the export copy out of the render.
for lc in bpy.context.view_layer.layer_collection.children:
    if lc.collection.name == "Poko_Export":
        lc.exclude = True
arm = bpy.data.objects["Poko_Rig"]
arm.data.pose_position = "REST"  # model shots show the rest pose, not the idle clip


# ------------------------------------------------------------------ lighting
def setup_studio(ground=False, bg=0.9):
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.film_transparent = False
    scene.eevee.taa_render_samples = 32
    scene.view_settings.view_transform = "Standard"
    world = bpy.data.worlds.new("Studio")
    world.use_nodes = True
    bg_node = world.node_tree.nodes["Background"]
    bg_node.inputs[0].default_value = (bg, bg, bg, 1)
    bg_node.inputs[1].default_value = 0.45
    scene.world = world

    def area(name, loc, rot, size, energy):
        d = bpy.data.lights.new(name, "AREA")
        d.energy = energy
        d.size = size
        ob = bpy.data.objects.new(name, d)
        ob.location = loc
        ob.rotation_euler = rot
        scene.collection.objects.link(ob)
        look_at(ob, Vector((0, 0, 2.5)))
        return ob

    area("Key", (-3.2, -4.0, 6.0), (0, 0, 0), 5.0, 280)
    area("Fill", (4.5, -3.0, 2.6), (0, 0, 0), 5.0, 80)
    area("Rim", (1.5, 5.0, 5.5), (0, 0, 0), 4.0, 130)

    if ground:
        bpy.ops.mesh.primitive_plane_add(size=40, location=(0, 0, 0))
        plane = bpy.context.object
        plane.name = "RenderGround"
        mat = bpy.data.materials.new("Ground")
        mat.use_nodes = True
        bsdf = mat.node_tree.nodes["Principled BSDF"]
        bsdf.inputs["Base Color"].default_value = (0.86, 0.86, 0.87, 1)
        bsdf.inputs["Roughness"].default_value = 0.9
        plane.data.materials.append(mat)


def look_at(ob, target):
    d = Vector(target) - ob.location
    ob.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()


cam_data = bpy.data.cameras.new("ShotCam")
cam = bpy.data.objects.new("ShotCam", cam_data)
scene.collection.objects.link(cam)
scene.camera = cam


def frame_ortho(res=(760, 900), center=(0, 0, 2.62), scale=6.1):
    scene.render.resolution_x, scene.render.resolution_y = res
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = scale
    cam.location = center


def frame_persp(loc, target, lens=62, res=(900, 900)):
    scene.render.resolution_x, scene.render.resolution_y = res
    cam_data.type = "PERSP"
    cam_data.lens = lens
    cam.location = Vector(loc)
    look_at(cam, Vector(target))


def render(name):
    scene.render.filepath = os.path.join(RENDERS, name + ".png")
    bpy.ops.render.render(write_still=True)
    print("rendered", name)


# --------------------------------------------------------------------- poses
def wrot(pb, axis, deg):
    R = Matrix.Rotation(math.radians(deg), 3, axis)
    B = pb.bone.matrix_local.to_3x3()
    return (B.inverted() @ R @ B).to_quaternion()


def clear_pose():
    for pb in arm.pose.bones:
        pb.rotation_quaternion = (1, 0, 0, 0)
        pb.location = (0, 0, 0)


def pose_arms_raised():
    clear_pose()
    arm.pose.bones["ArmL"].rotation_quaternion = wrot(arm.pose.bones["ArmL"], "Y", -78)
    arm.pose.bones["ArmR"].rotation_quaternion = wrot(arm.pose.bones["ArmR"], "Y", 78)
    bpy.context.view_layer.update()


def pose_walk():
    clear_pose()
    p = arm.pose.bones
    p["LegL"].rotation_quaternion = wrot(p["LegL"], "X", -32)
    p["LegR"].rotation_quaternion = wrot(p["LegR"], "X", 28)
    p["ArmL"].rotation_quaternion = wrot(p["ArmL"], "X", 26)
    p["ArmR"].rotation_quaternion = wrot(p["ArmR"], "X", -26)
    p["Torso"].rotation_quaternion = wrot(p["Torso"], "Z", 6)
    bpy.context.view_layer.update()


# ------------------------------------------------------------- bone overlay
def show_bones(on=True):
    """Draw the posed skeleton as thin octahedra so rig shots show the bones."""
    for ob in list(bpy.data.objects):
        if ob.name.startswith("RigDebug"):
            bpy.data.objects.remove(ob, do_unlink=True)
    if not on:
        return
    mat = bpy.data.materials.get("RigDebug")
    if mat is None:
        mat = bpy.data.materials.new("RigDebug")
        mat.use_nodes = True
        nt = mat.node_tree
        bsdf = nt.nodes["Principled BSDF"]
        bsdf.inputs["Base Color"].default_value = (1.0, 0.42, 0.05, 1)
        bsdf.inputs["Emission Color"].default_value = (1.0, 0.42, 0.05, 1)
        bsdf.inputs["Emission Strength"].default_value = 0.65
    for pb in arm.pose.bones:
        head = arm.matrix_world @ pb.head
        tail = arm.matrix_world @ pb.tail
        d = tail - head
        length = d.length
        if length < 1e-4:
            continue
        quat = d.to_track_quat("Z", "Y")
        r = max(0.035, min(0.07, length * 0.12))
        verts = [(0, 0, 0), (r, 0, length * 0.22), (0, r, length * 0.22),
                 (-r, 0, length * 0.22), (0, -r, length * 0.22), (0, 0, length)]
        faces = [(0, 1, 2), (0, 2, 3), (0, 3, 4), (0, 4, 1),
                 (5, 2, 1), (5, 3, 2), (5, 4, 3), (5, 1, 4)]
        me = bpy.data.meshes.new("RigDebug_mesh")
        me.from_pydata(verts, [], faces)
        me.update()
        ob = bpy.data.objects.new("RigDebug_" + pb.name, me)
        scene.collection.objects.link(ob)
        ob.matrix_world = Matrix.Translation(head) @ quat.to_matrix().to_4x4()
        me.materials.append(mat)


# --------------------------------------------------------------- UV layout
def uv_layout():
    """Draw the atlas with the model's UV islands over it (verification shot)."""
    try:
        import numpy as np
    except ImportError:
        print("numpy missing, skipping uv layout")
        return
    size = 1024
    atlas = next(n.image for n in bpy.data.materials["Poko_Body"].node_tree.nodes
                 if n.type == "TEX_IMAGE")
    base = np.array(atlas.pixels[:], dtype=np.float32).reshape(size, size, 4)
    canvas = base.copy()
    canvas[:, :, 3] = 1.0
    # grid + region borders in a light tint so islands read clearly
    canvas[:, :, :3] *= 0.82
    canvas = canvas[::-1]  # top-left origin for drawing

    def put(x, y, c):
        if 0 <= x < size and 0 <= y < size:
            canvas[y, x, :3] = c

    def line(x0, y0, x1, y1, c):
        n = int(max(abs(x1 - x0), abs(y1 - y0))) + 1
        for i in range(n + 1):
            t = i / n
            put(int(round(x0 + (x1 - x0) * t)), int(round(y0 + (y1 - y0) * t)), c)

    from build_poko import ATLAS, ATLAS_KEY, DIR_RECTS  # noqa: E402
    palette = [(0.15, 0.35, 0.85), (0.9, 0.35, 0.2), (0.15, 0.6, 0.3),
               (0.85, 0.55, 0.1), (0.5, 0.25, 0.75), (0.1, 0.55, 0.6)]
    ci = 0
    for ob_name in ("Poko_Torso", "Poko_ArmL", "Poko_ArmR", "Poko_LegL", "Poko_LegR"):
        col = palette[ci % len(palette)]
        ci += 1
        ob = bpy.data.objects[ob_name]
        me = ob.data
        uvl = me.uv_layers.active.data
        for poly in me.polygons:
            loops = list(poly.loop_indices)
            for i in range(len(loops)):
                a = uvl[loops[i]].uv
                b = uvl[loops[(i + 1) % len(loops)]].uv
                line(a[0] * size, (1 - a[1]) * size, b[0] * size, (1 - b[1]) * size, col)
    for rect in ATLAS["head"].values():
        x0, y0, x1, y1 = rect
        line(x0, y0, x1, y0, (0.1, 0.1, 0.1))
        line(x1, y0, x1, y1, (0.1, 0.1, 0.1))
        line(x1, y1, x0, y1, (0.1, 0.1, 0.1))
        line(x0, y1, x0, y0, (0.1, 0.1, 0.1))
    me = bpy.data.objects["Poko_Head"].data
    uvl = me.uv_layers.active.data
    for poly in me.polygons:
        loops = list(poly.loop_indices)
        for i in range(len(loops)):
            a = uvl[loops[i]].uv
            b = uvl[loops[(i + 1) % len(loops)]].uv
            line(a[0] * size, (1 - a[1]) * size, b[0] * size, (1 - b[1]) * size, (0.85, 0.1, 0.45))

    out = bpy.data.images.new("UVLayout", size, size, alpha=True)
    out.pixels = canvas[::-1].ravel()
    out.filepath_raw = os.path.join(RENDERS, "13_uv_layout.png")
    out.file_format = "PNG"
    out.save()
    print("rendered 13_uv_layout")


# -------------------------------------------------------------------- shots
def shot_ortho(loc, rot):
    frame_ortho()
    cam.location = Vector(loc)
    cam.rotation_euler = rot


SHOTS = {
    "01_front": lambda: shot_ortho((0, -8, 2.62), (math.radians(90), 0, 0)),
    "02_back": lambda: shot_ortho((0, 8, 2.62), (math.radians(90), 0, math.radians(180))),
    "03_left": lambda: shot_ortho((8, 0, 2.62), (math.radians(90), 0, math.radians(90))),
    "04_right": lambda: shot_ortho((-8, 0, 2.62), (math.radians(90), 0, math.radians(-90))),
    "05_top": lambda: shot_ortho((0, 0, 9), (0, 0, 0)),
    "06_bottom": lambda: shot_ortho((0, 0, -9), (math.radians(180), 0, 0)),
    "07_three_quarter": lambda: frame_persp((8.0, -11.4, 7.0), (0, 0, 2.55), 85, (900, 900)),
    "08_head_closeup": lambda: frame_persp((1.7, -3.7, 5.0), (0, 0, 4.6), 85, (900, 900)),
    "09_rig_rest": lambda: None,
    "10_rig_arms_raised": lambda: None,
    "11_walk_pose": lambda: None,
    "12_material_preview": lambda: None,
    "13_uv_layout": lambda: None,
}

wanted = [s for s in SHOTS if not ARGS or any(s.startswith(a) for a in ARGS)]

setup_studio()
for name in wanted:
    if name in ("09_rig_rest", "10_rig_arms_raised", "11_walk_pose", "12_material_preview"):
        continue
    SHOTS[name]()
    render(name)

BODY_OBJS = ("Poko_Torso", "Poko_ArmL", "Poko_ArmR", "Poko_LegL", "Poko_LegR",
             "Poko_Head", "Poko_Face")


def rig_render(name):
    """Body pass + skeleton-only pass composited, so bones read over the mesh."""
    import numpy as np

    show_bones(True)
    bpy.context.view_layer.update()
    tmp_a = os.path.join(RENDERS, "_rig_body.png")
    tmp_b = os.path.join(RENDERS, "_rig_bones.png")
    scene.render.film_transparent = False
    scene.render.filepath = tmp_a
    bpy.ops.render.render(write_still=True)
    for n in BODY_OBJS:
        bpy.data.objects[n].hide_render = True
    scene.render.film_transparent = True
    scene.render.filepath = tmp_b
    bpy.ops.render.render(write_still=True)
    for n in BODY_OBJS:
        bpy.data.objects[n].hide_render = False
    scene.render.film_transparent = False

    ia = bpy.data.images.load(tmp_a)
    ib = bpy.data.images.load(tmp_b)
    w, h = ia.size
    A = np.array(ia.pixels[:], dtype=np.float32).reshape(h, w, 4)
    B = np.array(ib.pixels[:], dtype=np.float32).reshape(h, w, 4)
    a = B[:, :, 3:4] * 0.92
    out = A.copy()
    out[:, :, :3] = A[:, :, :3] * (1.0 - a) + B[:, :, :3] * a
    out[:, :, 3] = 1.0
    img = bpy.data.images.new("rig_" + name, w, h)
    img.pixels = out.ravel()
    img.filepath_raw = os.path.join(RENDERS, name + ".png")
    img.file_format = "PNG"
    img.save()
    bpy.data.images.remove(ia)
    bpy.data.images.remove(ib)
    for p in (tmp_a, tmp_b):
        if os.path.exists(p):
            os.remove(p)
    print("rendered", name)


if any(s.startswith(("09", "10", "11")) for s in wanted):
    arm.data.pose_position = "POSE"
    if arm.animation_data:
        arm.animation_data.action = None
    for name, pose in (("09_rig_rest", clear_pose), ("10_rig_arms_raised", pose_arms_raised),
                       ("11_walk_pose", pose_walk)):
        if not any(name.startswith(a) for a in ARGS) and ARGS:
            continue
        pose()
        frame_persp((5.1, -10.0, 5.6), (0, 0, 2.62), 62, (900, 900))
        rig_render(name)
    show_bones(False)

if any(s.startswith("12") for s in wanted):
    clear_pose()
    setup_studio(ground=True, bg=0.9)
    frame_persp((6.6, -12.0, 5.0), (0, 0, 2.55), 70, (1000, 1000))
    render("12_material_preview")

if any(s.startswith("13") for s in wanted):
    uv_layout()
