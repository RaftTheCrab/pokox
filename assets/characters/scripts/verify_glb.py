"""Round-trip check: import export/Poko.glb into a fresh scene and verify it.

Run: blender -b --factory-startup -P scripts/verify_glb.py

Checks geometry, cylindrical head, bone hierarchy, rigid skin weights, materials
with embedded textures, the four animations and the attachment nodes, then
renders the re-imported character to renders/14_reimport.png.
"""
import math
import os
import sys

import bpy
from mathutils import Quaternion, Vector

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GLB = os.path.join(ROOT, "export", "Poko.glb")
RENDERS = os.path.join(ROOT, "renders")

bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
sc.render.fps = 30
bpy.ops.import_scene.gltf(filepath=GLB)

fails = []


def check(cond, msg):
    print(("  ok   " if cond else "  FAIL ") + msg)
    if not cond:
        fails.append(msg)


meshes_all = [o for o in bpy.data.objects if o.type == "MESH"]
arms = [o for o in bpy.data.objects if o.type == "ARMATURE"]
empties = [o for o in bpy.data.objects if o.type == "EMPTY"]
cams = [o for o in bpy.data.objects if o.type in ("CAMERA", "LIGHT")]
# the glTF importer adds an icosphere as a bone display shape; it is not asset data
meshes = [m for m in meshes_all if m.name in ("Poko_Body", "Poko_Face")]
shapes = [m for m in meshes_all if m not in meshes]

print("== import")
print("objects:", sorted(o.name for o in bpy.data.objects))
print("importer bone-display shapes (not exported data):", [m.name for m in shapes])
check(len(arms) == 1, f"one armature imported ({[a.name for a in arms]})")
check(len(meshes) == 2, f"skinned meshes imported ({[m.name for m in meshes]})")
check(not cams, "no cameras or lights exported")

arm = arms[0]
bones = [b.name for b in arm.data.bones]
check(sorted(bones) == sorted(["Root", "Torso", "Head", "ArmL", "ArmR", "LegL", "LegR"]),
      f"bone names {bones}")
parents = {b.name: (b.parent.name if b.parent else None) for b in arm.data.bones}
want = {"Root": None, "Torso": "Root", "Head": "Torso", "ArmL": "Torso",
        "ArmR": "Torso", "LegL": "Torso", "LegR": "Torso"}
check(parents == want, f"bone hierarchy {parents}")

total = 0
for m in meshes:
    m.data.calc_loop_triangles()
    total += len(m.data.loop_triangles)
    mods = [x for x in m.modifiers if x.type == "ARMATURE"]
    check(bool(mods) and mods[0].object == arm, f"{m.name} skinned to {arm.name}")
    print(f"{m.name}: tris={len(m.data.loop_triangles)} vgroups={[g.name for g in m.vertex_groups]}")
check(total <= 3500, f"triangles {total} <= 3500")

print("== head shape")
body = max(meshes, key=lambda m: len(m.data.vertices))
head_vg = body.vertex_groups.get("Head")
check(head_vg is not None, "Head vertex group survives export")
if head_vg:
    idx = head_vg.index
    hv = [v for v in body.data.vertices if any(g.group == idx and g.weight > 0.5 for g in v.groups)]
    co = [body.matrix_world @ v.co for v in hv]
    zs = [c.z for c in co]
    xs = [c.x for c in co]
    ys = [c.y for c in co]
    w, d, h = max(xs) - min(xs), max(ys) - min(ys), max(zs) - min(zs)
    print(f"head verts={len(hv)} size=({w:.3f},{d:.3f},{h:.3f}) z[{min(zs):.3f},{max(zs):.3f}]")
    check(abs(w - 1.25) < 0.01 and abs(d - 1.25) < 0.01, f"head width/depth 1.25 ({w:.3f},{d:.3f})")
    check(abs(h - 1.25) < 0.01, f"head height 1.25 ({h:.3f})")
    band = [c for c in co if abs(c.z - (min(zs) + 0.31)) < 0.02]
    radii = [math.hypot(c.x, c.y) for c in band]
    if radii:
        print(f"band-ring radius min={min(radii):.4f} max={max(radii):.4f} n={len(radii)}")
        check(abs(min(radii) - 0.625) < 0.01 and abs(max(radii) - 0.625) < 0.01,
              "head side band is a true cylinder of radius 0.625")
    angles = sorted({round(math.degrees(math.atan2(c.y, c.x)), 1) for c in band})
    print(f"distinct polar angles on the band ring: {len(angles)} (32-sided cylinder -> 32)")
    check(len(angles) >= 30, f"head cross-section is round ({len(angles)} angles)")
    cap = [c for c in co if c.z > max(zs) - 0.01]
    capr = [math.hypot(c.x, c.y) for c in cap]
    print(f"top cap vertices={len(cap)} max radius={max(capr):.4f} (flat disc, no pole)")
    check(len(cap) > 8 and max(capr) > 0.25, "head has a flat top disc, not a pole")

print("== weights")
rigid_ok = True
for m in meshes:
    for v in m.data.vertices:
        if len(v.groups) != 1 or abs(v.groups[0].weight - 1.0) > 1e-5:
            rigid_ok = False
            break
check(rigid_ok, "every vertex has a single 100% weight")

print("== materials / textures")
for mat in bpy.data.materials:
    if not mat.use_nodes:
        continue
    imgs = [n.image for n in mat.node_tree.nodes if n.type == "TEX_IMAGE" and n.image]
    print(f"{mat.name}: textures={[(i.name, tuple(i.size), i.has_data) for i in imgs]}")
    check(bool(imgs) and all(tuple(i.size)[0] > 0 and i.has_data for i in imgs),
          f"{mat.name} keeps its embedded texture")
check(not any("magenta" in m.name.lower() for m in bpy.data.materials), "no placeholder materials")

print("== animations")
acts = sorted(a.name for a in bpy.data.actions)
print("actions:", acts)
for want_name in ("Poko_Idle", "Poko_Walk", "Poko_Run", "Poko_Wave"):
    check(any(want_name in a for a in acts), f"animation {want_name} present")

print("== attachments")
bone_empties = [o for o in empties if o.parent_type == "BONE" or o.parent_bone]
print("empties:", sorted(o.name for o in empties))
check(len(empties) >= 20, f"attachment nodes imported ({len(empties)})")
expect = ["HatAttachment", "HairAttachment", "FaceFrontAttachment", "FaceCenterAttachment",
          "NeckAttachment", "BodyFrontAttachment", "BodyBackAttachment", "WaistFrontAttachment",
          "WaistBackAttachment", "WaistCenterAttachment", "LeftGripAttachment",
          "RightGripAttachment", "LeftShoulderAttachment", "RightShoulderAttachment",
          "LeftWristAttachment", "RightWristAttachment", "LeftKneeAttachment",
          "RightKneeAttachment", "LeftAnkleAttachment", "RightAnkleAttachment"]
names = [o.name for o in bpy.data.objects]
for e in expect:
    check(any(n.startswith(e) for n in names), f"attachment {e} found")

# attachment follows its bone
if empties:
    hat = next((o for o in empties if "Hat" in o.name), None)
    if hat:
        pb = arm.pose.bones["Head"]
        before = (arm.matrix_world @ hat.matrix_world.translation).copy()
        pb.rotation_mode = "QUATERNION"
        pb.rotation_quaternion = Quaternion((1, 0, 0), 0.5)
        bpy.context.view_layer.update()
        after = (arm.matrix_world @ hat.matrix_world.translation).copy()
        moved = (after - before).length
        print(f"HatAttachment moved {moved:.4f} with Head rotation")
        check(moved > 0.05, "attachment follows its bone")

print("== render reimport")
sc.render.engine = "BLENDER_EEVEE"
sc.render.resolution_x = sc.render.resolution_y = 900
world = bpy.data.worlds.new("W")
world.use_nodes = True
world.node_tree.nodes["Background"].inputs[0].default_value = (0.9, 0.9, 0.9, 1)
world.node_tree.nodes["Background"].inputs[1].default_value = 0.45
sc.world = world
sc.view_settings.view_transform = "Standard"
for loc, energy, size in (((-3.2, -4.0, 6.0), 280, 5.0), ((4.5, -3.0, 2.6), 80, 5.0),
                          ((1.5, 5.0, 5.5), 130, 4.0)):
    ld = bpy.data.lights.new("L", "AREA")
    ld.energy = energy
    ld.size = size
    lo = bpy.data.objects.new("L", ld)
    lo.location = loc
    sc.collection.objects.link(lo)
    d = Vector((0, 0, 2.5)) - lo.location
    lo.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
cd = bpy.data.cameras.new("C")
cam = bpy.data.objects.new("C", cd)
sc.collection.objects.link(cam)
sc.camera = cam
cd.lens = 85
cam.location = (8.0, -11.4, 7.0)
d = Vector((0, 0, 2.55)) - cam.location
cam.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
sc.render.filepath = os.path.join(RENDERS, "14_reimport.png")
bpy.ops.render.render(write_still=True)
print("rendered 14_reimport")

print()
if fails:
    print(f"FAILED {len(fails)} checks")
    for f in fails:
        print(" -", f)
    sys.exit(1)
print("ROUND TRIP PASSED")
