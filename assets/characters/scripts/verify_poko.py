"""Verify Poko.blend: geometry, UVs, materials, rig, weights, attachments.

Run: blender -b -P scripts/verify_poko.py

Prints a report and exits non-zero on a failed invariant.
"""
import os
import sys

import bpy

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
bpy.ops.wm.open_mainfile(filepath=os.path.join(ROOT, "Poko.blend"))

fails = []


def check(cond, msg):
    print(("  ok   " if cond else "  FAIL ") + msg)
    if not cond:
        fails.append(msg)


def tris(ob):
    me = ob.data
    return sum(len(p.vertices) - 2 for p in me.polygons if len(p.vertices) >= 3)


print("== objects")
parts = ["Poko_Torso", "Poko_ArmL", "Poko_ArmR", "Poko_LegL", "Poko_LegR", "Poko_Head", "Poko_Face"]
total_tris = 0
for name in parts:
    ob = bpy.data.objects.get(name)
    check(ob is not None, f"{name} exists")
    if not ob:
        continue
    ob.data.calc_loop_triangles()
    t = len(ob.data.loop_triangles)
    total_tris += t
    bb = [ob.matrix_world @ v.co for v in ob.data.vertices]
    mn = [min(v[i] for v in bb) for i in range(3)]
    mx = [max(v[i] for v in bb) for i in range(3)]
    mats = [s.material.name if s.material else "None" for s in ob.material_slots]
    print(f"{name:11s} tris={t:5d}  bbox X[{mn[0]:+.3f},{mx[0]:+.3f}] "
          f"Y[{mn[1]:+.3f},{mx[1]:+.3f}] Z[{mn[2]:+.3f},{mx[2]:+.3f}]  mat={mats} "
          f"uv={len(ob.data.uv_layers)} vgroups={[g.name for g in ob.vertex_groups]}")

check(total_tris <= 3500, f"triangle budget: {total_tris} <= 3500")

print("== dimensions (studs)")
dims = {
    "Poko_Torso": (2.0, 1.0, 2.0),
    "Poko_ArmL": (1.0, 1.0, 2.0),
    "Poko_ArmR": (1.0, 1.0, 2.0),
    "Poko_LegL": (1.0, 1.0, 2.0),
    "Poko_LegR": (1.0, 1.0, 2.0),
}
for name, want in dims.items():
    ob = bpy.data.objects[name]
    bb = [v.co for v in ob.data.vertices]
    got = tuple(round(max(v[i] for v in bb) - min(v[i] for v in bb), 3) for i in range(3))
    check(all(abs(g - w) < 1e-3 for g, w in zip(got, want)), f"{name} size {got} == {want}")

head = bpy.data.objects["Poko_Head"]
hb = [v.co for v in head.data.vertices]
print(f"head size {(round(max(v[0] for v in hb)-min(v[0] for v in hb),3), round(max(v[1] for v in hb)-min(v[1] for v in hb),3), round(max(v[2] for v in hb)-min(v[2] for v in hb),3))}"
      f" z[{round(min(v[2] for v in hb),3)},{round(max(v[2] for v in hb),3)}]")
print(f"head verts={len(hb)} (cylinder base 32 => beveled ring count)")

print("== materials / images")
for mat in bpy.data.materials:
    if not mat.use_nodes:
        continue
    imgs = [n.image for n in mat.node_tree.nodes if n.type == "TEX_IMAGE"]
    names = []
    for img in imgs:
        exists = os.path.exists(bpy.path.abspath(img.filepath)) if img.filepath else False
        names.append(f"{os.path.basename(img.filepath)} exists={exists} size={tuple(img.size)}")
        check(exists, f"texture file present for {mat.name}")
        check(tuple(img.size)[0] > 0, f"texture loaded for {mat.name}")
    print(f"{mat.name}: images={names}")

print("== uv checks")
for name in parts:
    ob = bpy.data.objects[name]
    uv = ob.data.uv_layers.active
    if not uv:
        check(False, f"{name} has a UV layer")
        continue
    us = [d.uv[0] for d in uv.data]
    vs = [d.uv[1] for d in uv.data]
    check(0.0 <= min(us) and max(us) <= 1.0 and 0.0 <= min(vs) and max(vs) <= 1.0,
          f"{name} uv in 0..1 (u {min(us):.3f}..{max(us):.3f}, v {min(vs):.3f}..{max(vs):.3f})")

# overlap test per object: rasterise triangles into a 1024 grid, count double hits
import numpy as np


def uv_overlap(ob, res=256):
    """Fraction of covered texels claimed by more than one triangle."""
    me = ob.data
    uv = me.uv_layers.active.data
    grid = np.zeros((res, res), dtype=np.int16)
    me.calc_loop_triangles()
    for tri in me.loop_triangles:
        pts = [uv[li].uv for li in tri.loops]
        xs = [p[0] * (res - 1) for p in pts]
        ys = [p[1] * (res - 1) for p in pts]
        x0, x1 = int(max(min(xs), 0)), int(min(max(xs), res - 1))
        y0, y1 = int(max(min(ys), 0)), int(min(max(ys), res - 1))
        if x1 <= x0 or y1 <= y0:
            x1, y1 = max(x1, x0 + 1), max(y1, y0 + 1)
        for py in range(y0, y1 + 1):
            for px in range(x0, x1 + 1):
                cx, cy = px + 0.5, py + 0.5
                d1 = (cx - xs[1]) * (ys[2] - ys[1]) - (xs[2] - xs[1]) * (cy - ys[1])
                d2 = (cx - xs[2]) * (ys[0] - ys[2]) - (xs[0] - xs[2]) * (cy - ys[2])
                d3 = (cx - xs[0]) * (ys[1] - ys[0]) - (xs[1] - xs[0]) * (cy - ys[0])
                if (d1 >= 0 and d2 >= 0 and d3 >= 0) or (d1 <= 0 and d2 <= 0 and d3 <= 0):
                    grid[py, px] += 1
    return float((grid > 1).sum()) / float(max((grid > 0).sum(), 1))


for name in parts:
    ob = bpy.data.objects[name]
    frac = uv_overlap(ob)
    print(f"{name:11s} uv bbox-overlap fraction {frac:.4f}")

print("== rig")
arm = bpy.data.objects["Poko_Rig"]
names = [b.name for b in arm.data.bones]
check(names == ["Root", "Torso", "Head", "ArmL", "ArmR", "LegL", "LegR"], f"bone set {names}")
for b in arm.data.bones:
    print(f"  {b.name:6s} parent={b.parent.name if b.parent else '-':6s} "
          f"head={tuple(round(x,3) for x in b.head_local)} tail={tuple(round(x,3) for x in b.tail_local)}")

for name, bone in (("Poko_Head", "Head"), ("Poko_Torso", "Torso"), ("Poko_ArmL", "ArmL"),
                   ("Poko_ArmR", "ArmR"), ("Poko_LegL", "LegL"), ("Poko_LegR", "LegR"),
                   ("Poko_Face", "Head")):
    ob = bpy.data.objects[name]
    mods = [m for m in ob.modifiers if m.type == "ARMATURE"]
    check(len(mods) == 1 and mods[0].object == arm, f"{name} armature modifier")
    vg = ob.vertex_groups.get(bone)
    check(vg is not None and len(ob.vertex_groups) == 1, f"{name} single vertex group {bone}")
    if vg:
        weights = []
        for v in ob.data.vertices:
            for g in v.groups:
                if g.group == vg.index:
                    weights.append(g.weight)
        check(len(weights) == len(ob.data.vertices) and all(abs(w - 1.0) < 1e-6 for w in weights),
              f"{name} rigid 100% weights ({len(weights)}/{len(ob.data.vertices)})")

print("== attachments")
att = bpy.data.objects["Poko_Attachments"] if "Poko_Attachments" in bpy.data.objects else None
empties = [o for o in bpy.data.objects if o.type == "EMPTY" and o.parent_type == "BONE"]
print(f"count={len(empties)}")
for o in sorted(empties, key=lambda o: o.name):
    p = o.matrix_world.translation
    print(f"  {o.name:24s} bone={o.parent_bone:5s} pos=({p.x:+.3f},{p.y:+.3f},{p.z:+.3f})")
check(len(empties) == 20, "20 attachments")

print()
if fails:
    print(f"FAILED {len(fails)} checks")
    for f in fails:
        print(" -", f)
    sys.exit(1)
print(f"ALL CHECKS PASSED ({total_tris} triangles)")
