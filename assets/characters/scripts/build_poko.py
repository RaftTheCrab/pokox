"""Build Poko: classic blocky R6 body, UVs, materials, R6 rig and attachments.

Run: blender -b --factory-startup -P scripts/build_poko.py

Dimensions follow the supplied six-view reference (measured with
measure_reference.py): torso 2x2x1 at Z 2..4, arms 1x1x2 at X +-1.5,
legs 1x1x2 at X +-0.5, head a 32-sided cylinder of diameter 1.25 and height
1.25 sitting on the torso top (Z 4.0..5.25, total height 5.25 studs).
"""
import math
import os

import bmesh
import bpy
from mathutils import Matrix, Vector

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BLEND = os.path.join(ROOT, "Poko.blend")
TEX = os.path.join(ROOT, "textures")

BEVEL_BLOCK = 0.05
BEVEL_BLOCK_SEG = 3
SHARP_ANGLE = math.radians(40.0)

HEAD_R = 0.625
HEAD_H = 1.25
HEAD_Z = 4.0
HEAD_CENTER_Z = HEAD_Z + HEAD_H / 2
HEAD_BEVEL = 0.31
HEAD_BEVEL_SEG = 6

PARTS = {
    "Poko_Torso": ((2.0, 1.0, 2.0), (0.0, 0.0, 3.0)),
    "Poko_ArmL": ((1.0, 1.0, 2.0), (1.5, 0.0, 3.0)),
    "Poko_ArmR": ((1.0, 1.0, 2.0), (-1.5, 0.0, 3.0)),
    "Poko_LegL": ((1.0, 1.0, 2.0), (0.5, 0.0, 1.0)),
    "Poko_LegR": ((1.0, 1.0, 2.0), (-0.5, 0.0, 1.0)),
}

ATLAS = {
    "torso": {"right": (0, 0, 64, 128), "top": (64, 0, 128, 64), "front": (64, 64, 128, 128),
              "left": (128, 64, 192, 128), "back": (192, 64, 256, 128), "bottom": (64, 192, 128, 256)},
    "armR": {"top": (64, 256, 128, 320), "outer": (0, 320, 64, 448), "front": (64, 320, 128, 448),
             "inner": (128, 320, 192, 448), "back": (192, 320, 256, 448), "bottom": (64, 448, 128, 512)},
    "armL": {"top": (320, 256, 384, 320), "inner": (256, 320, 320, 448), "front": (320, 320, 384, 448),
             "outer": (384, 320, 448, 448), "back": (448, 320, 512, 448), "bottom": (320, 448, 384, 512)},
    "legR": {"top": (64, 512, 128, 576), "outer": (0, 576, 64, 704), "front": (64, 576, 128, 704),
             "inner": (128, 576, 192, 704), "back": (192, 576, 256, 704), "bottom": (64, 704, 128, 768)},
    "legL": {"top": (320, 512, 384, 576), "inner": (256, 576, 320, 704), "front": (320, 576, 384, 704),
             "outer": (384, 576, 448, 704), "back": (448, 576, 512, 704), "bottom": (320, 704, 384, 768)},
    "head": {"top": (583, 4, 657, 71), "right": (516, 71, 583, 145), "front": (583, 71, 657, 145),
             "left": (657, 71, 724, 145), "back": (724, 71, 798, 145), "bottom": (583, 145, 657, 212)},
}
ATLAS_SIZE = 1024

DIR_RECTS = {
    "Poko_Torso": {"left": "left", "right": "right", "back": "back", "front": "front", "top": "top", "bottom": "bottom"},
    "Poko_ArmL": {"left": "outer", "right": "inner", "back": "back", "front": "front", "top": "top", "bottom": "bottom"},
    "Poko_ArmR": {"left": "inner", "right": "outer", "back": "back", "front": "front", "top": "top", "bottom": "bottom"},
    "Poko_LegL": {"left": "outer", "right": "inner", "back": "back", "front": "front", "top": "top", "bottom": "bottom"},
    "Poko_LegR": {"left": "inner", "right": "outer", "back": "back", "front": "front", "top": "top", "bottom": "bottom"},
}
ATLAS_KEY = {"Poko_Torso": "torso", "Poko_ArmL": "armL", "Poko_ArmR": "armR",
             "Poko_LegL": "legL", "Poko_LegR": "legR"}

BONE_OF = {"Poko_Head": "Head", "Poko_Torso": "Torso", "Poko_ArmL": "ArmL",
           "Poko_ArmR": "ArmR", "Poko_LegL": "LegL", "Poko_LegR": "LegR"}

VIEW = {
    "front": (Vector((1, 0, 0)), Vector((0, 0, 1))),
    "back": (Vector((-1, 0, 0)), Vector((0, 0, 1))),
    "left": (Vector((0, 1, 0)), Vector((0, 0, 1))),
    "right": (Vector((0, -1, 0)), Vector((0, 0, 1))),
    "top": (Vector((1, 0, 0)), Vector((0, 1, 0))),
    "bottom": (Vector((-1, 0, 0)), Vector((0, 1, 0))),
}


# --------------------------------------------------------------------- utils
def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.fps = 30
    sc.unit_settings.system = "NONE"


def new_collection(name):
    coll = bpy.data.collections.new(name)
    bpy.context.scene.collection.children.link(coll)
    return coll


def activate(ob):
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob


def smooth_with_sharp(ob, angle=SHARP_ANGLE):
    me = ob.data
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    bm = bmesh.new()
    bm.from_mesh(me)
    for e in bm.edges:
        if len(e.link_faces) == 2:
            e.smooth = e.calc_face_angle(0.0) <= angle
    bm.to_mesh(me)
    bm.free()
    me.update()


def uv_rect(rect):
    x0, y0, x1, y1 = rect
    return (x0 / ATLAS_SIZE, 1.0 - y1 / ATLAS_SIZE, x1 / ATLAS_SIZE, 1.0 - y0 / ATLAS_SIZE)


def uv_from_dirs(right, up, co, bounds):
    corners = [Vector((bounds[0][i], bounds[1][j], bounds[2][k]))
               for i in (0, 1) for j in (0, 1) for k in (0, 1)]
    rs = [c.dot(right) for c in corners]
    us = [c.dot(up) for c in corners]
    r0, r1, u0, u1 = min(rs), max(rs), min(us), max(us)
    return (co.dot(right) - r0) / (r1 - r0), (co.dot(up) - u0) / (u1 - u0)


# ------------------------------------------------------------------- geometry
def make_block(name, size, centre, coll):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=(0, 0, 0))
    ob = bpy.context.object
    ob.name = name
    ob.data.name = name + "_mesh"
    ob.scale = size
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    ob.location = centre
    bpy.ops.object.transform_apply(location=True)

    bev = ob.modifiers.new("Bevel", "BEVEL")
    bev.width = BEVEL_BLOCK
    bev.segments = BEVEL_BLOCK_SEG
    bev.limit_method = "ANGLE"
    bev.use_clamp_overlap = True
    apply_modifier(ob, bev)
    smooth_with_sharp(ob)
    for c in ob.users_collection:
        c.objects.unlink(ob)
    coll.objects.link(ob)
    return ob


def make_head(coll):
    bpy.ops.mesh.primitive_cylinder_add(vertices=32, radius=HEAD_R, depth=HEAD_H,
                                        location=(0, 0, HEAD_CENTER_Z))
    ob = bpy.context.object
    ob.name = "Poko_Head"
    ob.data.name = "Poko_Head_mesh"
    bev = ob.modifiers.new("Bevel", "BEVEL")
    bev.width = HEAD_BEVEL
    bev.segments = HEAD_BEVEL_SEG
    bev.limit_method = "ANGLE"
    bev.use_clamp_overlap = True
    apply_modifier(ob, bev)
    smooth_with_sharp(ob)
    for c in ob.users_collection:
        c.objects.unlink(ob)
    coll.objects.link(ob)
    return ob


def apply_modifier(ob, mod):
    activate(ob)
    bpy.ops.object.modifier_apply(modifier=mod.name)


# ------------------------------------------------------------------------- UV
def uv_blocks(ob):
    key = ATLAS_KEY[ob.name]
    rects = {slot: ATLAS[key][name] for slot, name in DIR_RECTS[ob.name].items()}
    me = ob.data
    while me.uv_layers:
        me.uv_layers.remove(me.uv_layers[0])
    bounds = [(min(v.co[i] for v in me.vertices), max(v.co[i] for v in me.vertices)) for i in range(3)]
    uv = me.uv_layers.new(name="UVMap")
    for poly in me.polygons:
        n = poly.normal
        axis = max(range(3), key=lambda i: abs(n[i]))
        sign = 1 if n[axis] > 0 else -1
        slot = {0: ("left", "right"), 1: ("back", "front"), 2: ("top", "bottom")}[axis][0 if sign > 0 else 1]
        right, up = VIEW[slot]
        u0, v0, u1, v1 = uv_rect(rects[slot])
        for li in poly.loop_indices:
            co = me.vertices[me.loops[li].vertex_index].co
            u, v = uv_from_dirs(right, up, co, bounds)
            uv.data[li].uv = (u0 + u * (u1 - u0), v0 + v * (v1 - v0))


def head_sector(angle):
    """angle in degrees, 0 = front (-Y), +90 = character left (+X)."""
    if -45 <= angle < 45:
        return "front", -45
    if 45 <= angle < 135:
        return "left", 45
    if angle >= 135 or angle < -135:
        return "back", 135
    return "right", -135


def uv_head(ob):
    me = ob.data
    z0, z1 = HEAD_Z, HEAD_Z + HEAD_H
    rects = ATLAS["head"]
    while me.uv_layers:
        me.uv_layers.remove(me.uv_layers[0])
    uv = me.uv_layers.new(name="UVMap")

    def cap_uv(li, co, slot):
        right, up = VIEW[slot]
        u0, v0, u1, v1 = uv_rect(rects[slot])
        u = co.dot(right) / (2 * HEAD_R) + 0.5
        v = co.dot(up) / (2 * HEAD_R) + 0.5
        uv.data[li].uv = (u0 + u * (u1 - u0), v0 + v * (v1 - v0))

    for poly in me.polygons:
        n = poly.normal
        if abs(n.z) > 0.62:
            slot = "top" if n.z > 0 else "bottom"
            for li in poly.loop_indices:
                cap_uv(li, me.vertices[me.loops[li].vertex_index].co, slot)
            continue
        sector, lo = head_sector(math.degrees(math.atan2(poly.center.x, -poly.center.y)))
        u0, v0, u1, v1 = uv_rect(rects[sector])
        for li in poly.loop_indices:
            co = me.vertices[me.loops[li].vertex_index].co
            a = math.degrees(math.atan2(co.x, -co.y))
            if sector == "back" and a < 0:
                a += 360
            u = min(max((a - lo) / 90.0, 0.002), 0.998)
            v = min(max((co.z - z0) / (z1 - z0), 0.002), 0.998)
            uv.data[li].uv = (u0 + u * (u1 - u0), v0 + v * (v1 - v0))


# ------------------------------------------------------------------ materials
def body_material():
    mat = bpy.data.materials.new("Poko_Body")
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(os.path.join(TEX, "Poko_Body_BaseColor.png"), check_existing=True)
    tex.image.colorspace_settings.name = "sRGB"
    tex.location = (-400, 200)
    nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.7
    bsdf.inputs["Metallic"].default_value = 0.0
    bsdf.inputs["Specular IOR Level"].default_value = 0.35
    mat.diffuse_color = (0.639, 0.635, 0.647, 1.0)
    return mat


def face_material():
    mat = bpy.data.materials.new("Poko_Face")
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(os.path.join(TEX, "face_default.png"), check_existing=True)
    tex.image.colorspace_settings.name = "sRGB"
    tex.location = (-400, 200)
    nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(tex.outputs["Alpha"], bsdf.inputs["Alpha"])
    bsdf.inputs["Roughness"].default_value = 0.7
    bsdf.inputs["Metallic"].default_value = 0.0
    bsdf.inputs["Specular IOR Level"].default_value = 0.25
    if hasattr(mat, "surface_render_method"):
        mat.surface_render_method = "DITHERED"
    if hasattr(mat, "blend_method"):
        mat.blend_method = "CLIP"
    mat.use_backface_culling = True
    if hasattr(mat, "use_transparent_shadow"):
        mat.use_transparent_shadow = True
    mat.diffuse_color = (0.05, 0.05, 0.06, 1.0)
    return mat


# ---------------------------------------------------------------- face decal
def make_face(coll, mat):
    rows, cols = 14, 14
    z0, z1 = 4.31, 4.93
    r = HEAD_R + 0.0025
    # square mapping: one UV unit measures the same distance in u and v, so a
    # shape drawn round in textures/face_default.png lands round on the head
    half = (z1 - z0) / (2 * r)
    verts, faces = [], []
    for i in range(rows + 1):
        z = z0 + (z1 - z0) * i / rows
        for j in range(cols + 1):
            a = -half + 2 * half * j / cols
            verts.append((r * math.sin(a), -r * math.cos(a), z))
    for i in range(rows):
        for j in range(cols):
            a = i * (cols + 1) + j
            faces.append((a, a + 1, a + cols + 2, a + cols + 1))
    me = bpy.data.meshes.new("Poko_Face_mesh")
    me.from_pydata(verts, [], faces)
    me.validate()
    ob = bpy.data.objects.new("Poko_Face", me)
    coll.objects.link(ob)
    for poly in me.polygons:
        c = poly.center
        if poly.normal.x * c.x + poly.normal.y * c.y < 0:
            poly.flip()
    me.update()
    uv = me.uv_layers.new(name="UVMap")
    for poly in me.polygons:
        for li in poly.loop_indices:
            co = me.vertices[me.loops[li].vertex_index].co
            a = math.atan2(co.x, -co.y)
            uv.data[li].uv = (min(max((a + half) / (2 * half), 0.0), 1.0),
                              min(max((co.z - z0) / (z1 - z0), 0.0), 1.0))
    me.materials.append(mat)
    smooth_with_sharp(ob, math.radians(60))
    return ob


# ----------------------------------------------------------------------- rig
BONES = [
    ("Root", (0, 0, 0.0), (0, 0, 1.0), None),
    ("Torso", (0, 0, 2.0), (0, 0, 4.0), "Root"),
    ("Head", (0, 0, 4.0), (0, 0, HEAD_Z + HEAD_H), "Torso"),
    ("ArmL", (1.5, 0, 4.0), (1.5, 0, 2.0), "Torso"),
    ("ArmR", (-1.5, 0, 4.0), (-1.5, 0, 2.0), "Torso"),
    ("LegL", (0.5, 0, 2.0), (0.5, 0, 0.0), "Torso"),
    ("LegR", (-0.5, 0, 2.0), (-0.5, 0, 0.0), "Torso"),
]

ATTACHMENTS = [
    ("HatAttachment", "Head", (0.0, 0.0, HEAD_Z + HEAD_H)),
    ("HairAttachment", "Head", (0.0, 0.22, HEAD_Z + HEAD_H - 0.06)),
    ("FaceFrontAttachment", "Head", (0.0, -HEAD_R, 4.72)),
    ("FaceCenterAttachment", "Head", (0.0, 0.0, HEAD_CENTER_Z)),
    ("NeckAttachment", "Head", (0.0, 0.0, HEAD_Z)),
    ("BodyFrontAttachment", "Torso", (0.0, -0.5, 3.0)),
    ("BodyBackAttachment", "Torso", (0.0, 0.5, 3.0)),
    ("WaistFrontAttachment", "Torso", (0.0, -0.5, 2.1)),
    ("WaistBackAttachment", "Torso", (0.0, 0.5, 2.1)),
    ("WaistCenterAttachment", "Torso", (0.0, 0.0, 2.0)),
    ("LeftGripAttachment", "ArmL", (1.5, 0.0, 2.06)),
    ("RightGripAttachment", "ArmR", (-1.5, 0.0, 2.06)),
    ("LeftShoulderAttachment", "ArmL", (1.5, 0.0, 4.0)),
    ("RightShoulderAttachment", "ArmR", (-1.5, 0.0, 4.0)),
    ("LeftWristAttachment", "ArmL", (1.5, 0.0, 2.25)),
    ("RightWristAttachment", "ArmR", (-1.5, 0.0, 2.25)),
    ("LeftKneeAttachment", "LegL", (0.5, 0.0, 1.0)),
    ("RightKneeAttachment", "LegR", (-0.5, 0.0, 1.0)),
    ("LeftAnkleAttachment", "LegL", (0.5, 0.0, 0.1)),
    ("RightAnkleAttachment", "LegR", (-0.5, 0.0, 0.1)),
]


def build_rig(coll):
    data = bpy.data.armatures.new("Poko_Rig")
    arm = bpy.data.objects.new("Poko_Rig", data)
    coll.objects.link(arm)
    activate(arm)
    bpy.ops.object.mode_set(mode="EDIT")
    ebs = data.edit_bones
    for name, head, tail, parent in BONES:
        eb = ebs.new(name)
        eb.head = head
        eb.tail = tail
        eb.align_roll(Vector((0, -1, 0)))
        if parent:
            eb.parent = ebs[parent]
            eb.use_connect = name == "Head"
    bpy.ops.object.mode_set(mode="OBJECT")
    data.display_type = "OCTAHEDRAL"
    arm.show_in_front = True
    for pb in arm.pose.bones:
        pb.rotation_mode = "QUATERNION"
    return arm


def bind(ob, arm, bone):
    vg = ob.vertex_groups.new(name=bone)
    vg.add(list(range(len(ob.data.vertices))), 1.0, "REPLACE")
    mod = ob.modifiers.new("Armature", "ARMATURE")
    mod.object = arm
    mod.use_vertex_groups = True
    ob.parent = arm


def build_attachments(arm, coll):
    for name, bone, pos in ATTACHMENTS:
        ob = bpy.data.objects.new(name, None)
        ob.empty_display_type = "PLAIN_AXES"
        ob.empty_display_size = 0.15
        coll.objects.link(ob)
        ob.parent = arm
        ob.parent_type = "BONE"
        ob.parent_bone = bone
        bpy.context.view_layer.update()
        ob.matrix_world = Matrix.Translation(Vector(pos))
        ob["poko_bone"] = bone
    bpy.context.view_layer.update()


def main():
    reset_scene()
    coll = new_collection("Poko")
    rig_coll = new_collection("Poko_Rig")
    att_coll = new_collection("Poko_Attachments")

    parts = {}
    for name, (size, centre) in PARTS.items():
        parts[name] = make_block(name, size, centre, coll)
    parts["Poko_Head"] = make_head(coll)

    body_mat = body_material()
    for name, ob in parts.items():
        ob.data.materials.clear()
        ob.data.materials.append(body_mat)
        if name == "Poko_Head":
            uv_head(ob)
        else:
            uv_blocks(ob)
        ob.color = (0.639, 0.635, 0.647, 1.0)

    face = make_face(coll, face_material())

    arm = build_rig(rig_coll)
    for name, ob in parts.items():
        bind(ob, arm, BONE_OF[name])
    bind(face, arm, "Head")
    build_attachments(arm, att_coll)

    for img in bpy.data.images:
        if img.filepath:
            img.filepath = "//textures/" + os.path.basename(img.filepath)

    bpy.context.scene.frame_set(0)
    bpy.ops.wm.save_as_mainfile(filepath=BLEND)
    print("saved", BLEND)


if __name__ == "__main__":
    main()
