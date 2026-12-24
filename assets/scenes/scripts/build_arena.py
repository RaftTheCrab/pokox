"""Build the arena_demo meshes with bmesh and render preview sheets.

Run: blender -b -P assets/scenes/scripts/build_arena.py

The runtime PMES format keeps only positions and normals, so the arena has to
read from silhouette and relief alone: stepped tiers, a crenellated parapet,
fluted faces, chamfered bands and fins. Scale comes from arena_demo.pkx --
metres, +Z up in Blender, exported with +Y up; arena_floor sits at the origin,
pillar_north at engine y=1 (mesh centred on z=0, 2 m tall) and goal_pad at
engine y=0.1 (mesh spans z=-0.1..0).

GLBs and previews go to assets/scenes/export/; the runtime files in assets/
are written by tools/assetpack/poko_glb2pmes from those GLBs.
"""
import math
import os

import bmesh
import bpy
from mathutils import Vector

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
ASSETS = os.path.join(ROOT, "assets")
EXPORT = os.path.join(ASSETS, "scenes", "export")
TAU = math.pi * 2.0

os.makedirs(EXPORT, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)


# --------------------------------------------------------------------- helpers
def circle(segments, phase=0.0):
    return [phase + TAU * i / segments for i in range(segments)]


def finalize(bm, name):
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    for face in bm.faces:
        face.smooth = True
    for edge in bm.edges:
        if len(edge.link_faces) == 2 and edge.calc_face_angle(0.0) > math.radians(30.0):
            edge.smooth = False
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    return obj


def bevel(bm, offset, segments=2, angle=26.0):
    picked = [
        e for e in bm.edges
        if len(e.link_faces) == 2 and e.calc_face_angle(0.0) > math.radians(angle)
    ]
    if not picked:
        return
    bmesh.ops.bevel(
        bm,
        geom=picked,
        offset=offset,
        offset_type="OFFSET",
        segments=segments,
        profile=0.5,
        affect="EDGES",
        clamp_overlap=True,
    )


def lathe(name, profile, seg=96, phase=0.0, chamfer=0.014):
    """Closed surface of revolution from (radius, z), bottom to top."""
    bm = bmesh.new()
    rings = []
    for radius, z in profile:
        rings.append([bm.verts.new((radius * math.cos(t), radius * math.sin(t), z))
                      for t in circle(seg, phase)])
    for lower, upper in zip(rings, rings[1:]):
        for i in range(seg):
            j = (i + 1) % seg
            try:
                bm.faces.new((lower[i], lower[j], upper[j], upper[i]))
            except ValueError:
                pass
    bm.faces.new(list(reversed(rings[0])))
    bm.faces.new(rings[-1])
    bevel(bm, chamfer, 2, 26.0)
    return finalize(bm, name)


def annulus(name, r_inner, r_outer, z0, z1, seg=96, phase=0.0, chamfer=0.010):
    bm = bmesh.new()
    levels = []
    for radius, z in ((r_inner, z0), (r_outer, z0), (r_outer, z1), (r_inner, z1)):
        levels.append([bm.verts.new((radius * math.cos(t), radius * math.sin(t), z))
                       for t in circle(seg, phase)])
    for a, b in zip(levels, levels[1:] + levels[:1]):
        for i in range(seg):
            j = (i + 1) % seg
            bm.faces.new((a[i], a[j], b[j], b[i]))
    bevel(bm, chamfer, 2, 26.0)
    return finalize(bm, name)


def wedge_ring(name, r0, r1, a0, a1, z0, z1, chamfer=0.008):
    """One radial deck plate with flat sides, used to tile the arena deck."""
    bm = bmesh.new()

    def pair(radius, z):
        return [bm.verts.new((radius * math.cos(a0), radius * math.sin(a0), z)),
                bm.verts.new((radius * math.cos(a1), radius * math.sin(a1), z))]

    inner_low, outer_low = pair(r0, z0), pair(r1, z0)
    inner_high, outer_high = pair(r0, z1), pair(r1, z1)
    bm.faces.new((inner_low[0], inner_low[1], outer_low[1], outer_low[0]))
    bm.faces.new((inner_high[0], outer_high[0], outer_high[1], inner_high[1]))
    bm.faces.new((inner_low[0], inner_high[0], inner_high[1], inner_low[1]))
    bm.faces.new((outer_low[0], outer_low[1], outer_high[1], outer_high[0]))
    bm.faces.new((inner_low[0], outer_low[0], outer_high[0], inner_high[0]))
    bm.faces.new((inner_low[1], inner_high[1], outer_high[1], outer_low[1]))
    bevel(bm, chamfer, 2, 24.0)
    return finalize(bm, name)


def torus(name, major, minor, z, major_seg=96, minor_seg=12):
    bm = bmesh.new()
    rings = []
    for i in range(major_seg):
        a = TAU * i / major_seg
        center = Vector((major * math.cos(a), major * math.sin(a), z))
        inward = Vector((math.cos(a), math.sin(a), 0.0))
        rings.append([bm.verts.new(center + inward * (minor * math.cos(b))
                                   + Vector((0.0, 0.0, minor * math.sin(b))))
                      for b in circle(minor_seg)])
    for i in range(major_seg):
        j = (i + 1) % major_seg
        for k in range(minor_seg):
            l = (k + 1) % minor_seg
            bm.faces.new((rings[i][k], rings[i][l], rings[j][l], rings[j][k]))
    return finalize(bm, name)


def box(name, sx, sy, sz, center=(0.0, 0.0, 0.0), chamfer=0.014):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=(sx, sy, sz), verts=bm.verts)
    bmesh.ops.translate(bm, vec=center, verts=bm.verts)
    bevel(bm, chamfer, 2, 20.0)
    return finalize(bm, name)


def fin(name, r0, r1, width, height, angle, z0=0.0):
    """Tapered blade pointing along +X, rooted at z0."""
    hw = width * 0.5
    base = [(r0, -hw, z0), (r1, -hw * 0.45, z0), (r1, hw * 0.45, z0), (r0, hw, z0)]
    top = [(r0, -hw * 0.45, z0 + height), (r1, -hw * 0.18, z0 + height * 0.55),
           (r1, hw * 0.18, z0 + height * 0.55), (r0, hw * 0.45, z0 + height)]
    bm = bmesh.new()
    low = [bm.verts.new(p) for p in base]
    high = [bm.verts.new(p) for p in top]
    bm.faces.new(list(reversed(low)))
    bm.faces.new(high)
    for i in range(4):
        j = (i + 1) % 4
        bm.faces.new((low[i], low[j], high[j], high[i]))
    bevel(bm, 0.008, 2, 24.0)
    obj = finalize(bm, name)
    obj.rotation_euler = (0.0, 0.0, angle)
    return obj


def radial_box(name, radius, angle, depth, width, z0, z1):
    obj = box(name, depth, width, z1 - z0, (radius, 0.0, (z0 + z1) * 0.5), 0.016)
    obj.rotation_euler = (0.0, 0.0, angle)
    return obj


def join(objects, name):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    bpy.ops.object.join()
    joined = bpy.context.view_layer.objects.active
    joined.name = name
    joined.data.name = name + "_mesh"
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    return joined


# ----------------------------------------------------------------- arena floor
def build_arena_floor():
    parts = [
        # drum with a chamfered skirt; its top is the groove floor at z=0
        lathe("floor_drum",
              [(8.80, -0.55), (8.99, -0.46), (9.01, -0.16), (8.97, -0.03),
               (8.86, 0.0)],
              seg=128, chamfer=0.02),
        # raised walkway and the colonnade that frames the arena
        annulus("floor_walkway", 7.52, 8.84, 0.0, 0.16, seg=128),
        annulus("floor_rail", 8.56, 8.90, 0.92, 1.05, seg=128),
        lathe("floor_hub", [(1.94, 0.0), (1.94, 0.05), (1.84, 0.075), (0.02, 0.08)],
              seg=96),
    ]
    for k in range(48):
        parts.append(radial_box("floor_post_%02d" % k, 8.72, TAU * k / 48.0,
                                0.18, 0.22, 0.16, 0.92))
    # deck tiled into 12 radial plates per band; the narrow gaps drop to the
    # drum top and read as deep grooves from any angle
    bands = ((1.98, 3.36, 0.045), (3.40, 5.16, 0.045), (5.20, 6.96, 0.045),
             (7.00, 7.50, 0.07))
    gap = math.radians(1.4)
    for band, (r0, r1, top) in enumerate(bands):
        for k in range(12):
            base = TAU * k / 12.0
            parts.append(wedge_ring("floor_plate_%d_%02d" % (band, k), r0, r1,
                                    base + gap * 0.5,
                                    base + TAU / 12.0 - gap * 0.5, 0.0, top))
    # hub emblem: ring, octagonal medallion and eight bolts inside it
    parts += [
        annulus("floor_strap_a", 3.30, 3.42, 0.045, 0.062, seg=128),
        annulus("floor_strap_b", 5.10, 5.22, 0.045, 0.062, seg=128),
        annulus("floor_emblem", 1.14, 1.30, 0.08, 0.115, seg=96),
        annulus("floor_emblem_outer", 1.58, 1.70, 0.08, 0.10, seg=96),
        lathe("floor_medallion", [(0.62, 0.08), (0.62, 0.125), (0.56, 0.145), (0.02, 0.15)],
              seg=8, phase=math.pi / 8.0),
    ]
    for k in range(8):
        a = TAU * k / 8.0 + math.pi / 8.0
        parts.append(radial_box("floor_bolt_%d" % k, 0.46, a, 0.10, 0.10, 0.15, 0.185))
    return join(parts, "arena_floor")


# ---------------------------------------------------------------------- pillar
def build_pillar():
    shaft_bottom, shaft_top = -0.72, 0.52
    flutes, seg, levels = 12, 144, 28
    parts = [
        lathe("pillar_plinth", [(0.75, -1.0), (0.75, -0.90), (0.70, -0.875), (0.02, -0.87)],
              seg=8, phase=math.pi / 8.0, chamfer=0.025),
        lathe("pillar_step", [(0.66, -0.87), (0.66, -0.84), (0.62, -0.825), (0.02, -0.82)],
              seg=8, phase=math.pi / 8.0, chamfer=0.016),
        lathe("pillar_flare", [(0.60, -0.82), (0.56, -0.79), (0.52, -0.75),
                               (0.50, -0.72)], seg=64),
    ]

    bm = bmesh.new()
    rings = []
    for level in range(levels + 1):
        t = level / levels
        z = shaft_bottom + (shaft_top - shaft_bottom) * t
        taper = 0.50 - 0.11 * t
        bulge = 0.008 * math.sin(math.pi * min(1.0, t * 0.85))
        ring = []
        for i in range(seg):
            a = TAU * i / seg
            r = taper + bulge + 0.045 * math.cos(flutes * a)
            ring.append(bm.verts.new((r * math.cos(a), r * math.sin(a), z)))
        rings.append(ring)
    for lower, upper in zip(rings, rings[1:]):
        for i in range(seg):
            j = (i + 1) % seg
            bm.faces.new((lower[i], lower[j], upper[j], upper[i]))
    bm.faces.new(list(reversed(rings[0])))
    bm.faces.new(rings[-1])
    parts.append(finalize(bm, "pillar_shaft"))

    parts += [
        # machined base ring sits proud of the flute crests instead of biting
        # into them, which a torus band could not do
        lathe("pillar_ring", [(0.56, -0.72), (0.56, -0.665), (0.53, -0.640)],
              seg=64, chamfer=0.008),
        lathe("pillar_collar", [(0.40, 0.52), (0.46, 0.56), (0.52, 0.60), (0.46, 0.635)],
              seg=64),
        lathe("pillar_cap_low", [(0.52, 0.635), (0.52, 0.72), (0.47, 0.738), (0.02, 0.743)],
              seg=8, phase=math.pi / 8.0),
        # pyramidion closing the 2 m silhouette
        lathe("pillar_spike", [(0.34, 0.743), (0.34, 0.79), (0.03, 0.985)],
              seg=4, phase=math.pi / 4.0, chamfer=0.006),
    ]
    return join(parts, "pillar")


# ------------------------------------------------------------------- goal pad
def build_goal_pad():
    parts = [
        lathe("pad_plinth", [(1.12, -0.10), (1.12, -0.03), (1.06, 0.02), (0.02, 0.03)],
              seg=24, chamfer=0.012),
        annulus("pad_rim", 0.92, 1.10, 0.03, 0.16, seg=96),
        # sunken dish between rim and scoring disc
        lathe("pad_dish", [(0.92, 0.03), (0.84, 0.005), (0.62, 0.02)],
              seg=96, chamfer=0.008),
        annulus("pad_groove", 0.70, 0.78, 0.018, 0.045, seg=96),
        lathe("pad_score_disc", [(0.52, 0.02), (0.52, 0.085), (0.46, 0.105), (0.02, 0.11)],
              seg=96),
        annulus("pad_score_ring", 0.30, 0.36, 0.11, 0.128, seg=64),
    ]
    # eight compass blocks on the rim, each carried outward by a fin at the
    # same angle so the pad reads as a target rather than a gear
    for k in range(8):
        a = TAU * k / 8.0
        parts.append(radial_box("pad_tooth_%d" % k, 1.00, a, 0.24, 0.30, 0.16, 0.235))
        parts.append(fin("pad_fin_%d" % k, 1.08, 1.42, 0.16, 0.20, a, z0=-0.10))
    return join(parts, "goal_pad")


# --------------------------------------------------------------------- export
def export_glb(obj, path):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    kwargs = dict(
        filepath=path,
        export_format="GLB",
        use_selection=True,
        export_apply=True,
        export_yup=True,
        export_normals=True,
        export_texcoords=False,
        export_materials="NONE",
        export_cameras=False,
        export_lights=False,
        export_animations=False,
    )
    try:
        bpy.ops.export_scene.gltf(**kwargs)
    except TypeError as exc:
        print("retry without unsupported args:", exc)
        for key in ("export_yup", "export_texcoords", "export_materials"):
            kwargs.pop(key, None)
        bpy.ops.export_scene.gltf(**kwargs)
    print("wrote", os.path.basename(path), os.path.getsize(path), "bytes")


def report(obj):
    obj.data.calc_loop_triangles()
    dims = obj.dimensions
    print("%-12s verts=%-6d tris=%-6d dims=(%.3f, %.3f, %.3f)"
          % (obj.name, len(obj.data.vertices), len(obj.data.loop_triangles),
             dims.x, dims.y, dims.z))


objects = [build_arena_floor(), build_pillar(), build_goal_pad()]
for obj in objects:
    report(obj)
for obj in objects:
    export_glb(obj, os.path.join(EXPORT, obj.name + ".glb"))


# -------------------------------------------------------------------- preview
# arena_demo.pkx: pillar at engine (0, 1, -6), pad at (0, 0.1, 6); engine +Y is
# up and +Z north, so Blender sees (0, 6, 1) and (0, -6, 0.1).
objects[0].location = (0.0, 0.0, 0.0)
objects[1].location = (0.0, 6.0, 1.0)
objects[2].location = (0.0, -6.0, 0.1)


def material(name, color, metallic=0.0, roughness=0.6):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (*color, 1.0)
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = roughness
    return mat


materials = {
    "arena_floor": material("floor_mat", (0.16, 0.165, 0.18), 0.40, 0.42),
    "pillar": material("pillar_mat", (0.42, 0.40, 0.36), 0.35, 0.42),
    "goal_pad": material("pad_mat", (0.055, 0.16, 0.17), 0.45, 0.28),
}
for obj in objects:
    obj.data.materials.append(materials[obj.name])

ground = box("preview_ground", 46.0, 46.0, 0.2, (0.0, 0.0, -0.66), chamfer=0.01)
ground.data.materials.append(material("ground_mat", (0.028, 0.030, 0.034), 0.0, 0.92))

for name, location, size, energy in (
    ("key", (11.0, -13.0, 15.0), 10.0, 1800.0),
    ("fill", (-12.0, -7.0, 7.0), 8.0, 1100.0),
    ("rim", (-2.0, 14.0, 9.0), 7.0, 1200.0),
    ("low", (0.0, -3.0, 1.2), 5.0, 320.0),
):
    data = bpy.data.lights.new(name, "AREA")
    data.energy = energy
    data.size = size
    light = bpy.data.objects.new(name, data)
    light.location = location
    light.rotation_euler = (Vector((0.0, 0.0, 0.5)) - light.location).to_track_quat(
        "-Z", "Y").to_euler()
    bpy.context.collection.objects.link(light)

camera_data = bpy.data.cameras.new("preview_cam")
camera = bpy.data.objects.new("preview_cam", camera_data)
bpy.context.collection.objects.link(camera)

scene = bpy.context.scene
scene.camera = camera
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = 64
scene.cycles.use_denoising = True
scene.render.resolution_x = 1200
scene.render.resolution_y = 700
scene.view_settings.look = "AgX - Medium High Contrast"
scene.world = bpy.data.worlds.new("preview_world")
scene.world.use_nodes = True
scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.030, 0.034, 0.045, 1.0)
scene.world.node_tree.nodes["Background"].inputs[1].default_value = 1.0


def render(name, location, target, lens):
    path = os.path.join(EXPORT, name)
    camera.location = Vector(location)
    camera.rotation_euler = (Vector(target) - camera.location).to_track_quat(
        "-Z", "Y").to_euler()
    camera_data.lens = lens
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)
    print("wrote", name, os.path.getsize(path), "bytes")


render("arena_preview.png", (17.0, -19.0, 12.0), (0.0, 0.0, 0.9), 40.0)
render("arena_floor_detail.png", (9.0, -9.0, 2.2), (0.0, 0.0, 0.55), 38.0)
render("arena_detail.png", (4.4, 1.8, 2.6), (0.0, 6.0, 1.0), 58.0)
render("goal_pad_detail.png", (3.2, -8.1, 2.0), (0.0, -6.0, 0.08), 52.0)
