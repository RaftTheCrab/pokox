"""Export Poko: combined skinned mesh, Poko.glb, manifest and README.

Run: blender -b -P scripts/export_poko.py

The six editable body parts and Poko_Face stay in the .blend; the export uses a
joined copy (Poko_Body) that keeps the rigid vertex groups, plus the separate
face decal mesh so it stays replaceable.
"""
import json
import os
import sys

import bpy

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BLEND = os.path.join(ROOT, "Poko.blend")
EXPORT = os.path.join(ROOT, "export")
sys.path.insert(0, os.path.join(ROOT, "scripts"))
from build_poko import ATLAS, PARTS, BONES  # noqa: E402

os.makedirs(EXPORT, exist_ok=True)
bpy.ops.wm.open_mainfile(filepath=BLEND)
scene = bpy.context.scene
arm = bpy.data.objects["Poko_Rig"]
PARTS_ALL = ["Poko_Torso", "Poko_ArmL", "Poko_ArmR", "Poko_LegL", "Poko_LegR", "Poko_Head"]


# ------------------------------------------------- combined skinned export mesh
def build_combined():
    coll = bpy.data.collections.get("Poko_Export")
    if coll is None:
        coll = bpy.data.collections.new("Poko_Export")
        scene.collection.children.link(coll)
    old = bpy.data.objects.get("Poko_Body")
    if old:
        bpy.data.objects.remove(old, do_unlink=True)
    dups = []
    for name in PARTS_ALL:
        src = bpy.data.objects[name]
        dup = src.copy()
        dup.data = src.data.copy()
        dup.name = name + "_export"
        coll.objects.link(dup)
        dup.parent = arm
        for m in dup.modifiers:
            if m.type == "ARMATURE":
                m.object = arm
        dups.append(dup)
    bpy.ops.object.select_all(action="DESELECT")
    for d in dups:
        d.select_set(True)
    bpy.context.view_layer.objects.active = dups[0]
    bpy.ops.object.join()
    body = bpy.context.view_layer.objects.active
    body.name = "Poko_Body"
    body.data.name = "Poko_Body_mesh"
    body.data.calc_loop_triangles()
    print("Poko_Body tris:", len(body.data.loop_triangles),
          "vgroups:", [g.name for g in body.vertex_groups])
    return body


body = build_combined()
face = bpy.data.objects["Poko_Face"]

# ------------------------------------------------------------------- glTF export
bpy.ops.object.select_all(action="DESELECT")
selected = [arm, body, face] + [o for o in bpy.data.objects if o.type == "EMPTY"]
for o in selected:
    o.select_set(True)
bpy.context.view_layer.objects.active = arm

glb = os.path.join(EXPORT, "Poko.glb")
kwargs = dict(
    filepath=glb,
    export_format="GLB",
    use_selection=True,
    export_apply=False,
    export_yup=True,
    export_texcoords=True,
    export_normals=True,
    export_materials="EXPORT",
    export_image_format="AUTO",
    export_skins=True,
    export_animations=True,
    export_animation_mode="ACTIONS",
    export_bake_animation=False,
    export_anim_slide_to_zero=False,
    export_optimize_animation_size=False,
    export_extras=True,
    export_cameras=False,
    export_lights=False,
    export_nla_strips=False,
)
try:
    bpy.ops.export_scene.gltf(**kwargs)
except TypeError as exc:
    print("retry without unsupported args:", exc)
    for k in ("export_bake_animation", "export_anim_slide_to_zero",
              "export_optimize_animation_size", "export_nla_strips"):
        kwargs.pop(k, None)
    bpy.ops.export_scene.gltf(**kwargs)
print("wrote", glb, os.path.getsize(glb), "bytes")

# ---------------------------------------------------------------------- manifest
def bbox(objs):
    pts = []
    for ob in objs:
        pts += [ob.matrix_world @ v.co for v in ob.data.vertices]
    mn = [round(min(p[i] for p in pts), 4) for i in range(3)]
    mx = [round(max(p[i] for p in pts), 4) for i in range(3)]
    return mn, mx


mn, mx = bbox([bpy.data.objects[n] for n in PARTS_ALL])
parts_doc = {}
for name in PARTS_ALL:
    ob = bpy.data.objects[name]
    p0, p1 = bbox([ob])
    ob.data.calc_loop_triangles()
    parts_doc[name] = {
        "size_studs": [round(p1[i] - p0[i], 4) for i in range(3)],
        "min": p0,
        "max": p1,
        "bone": next(g.name for g in ob.vertex_groups),
        "triangles": len(ob.data.loop_triangles),
    }
head = bpy.data.objects["Poko_Head"]
parts_doc["Poko_Head"].update({"primitive": "cylinder", "vertices": 32,
                               "radius": 0.625, "height": 1.25,
                               "bevel_width": 0.31, "bevel_segments": 6})

face_ob = bpy.data.objects["Poko_Face"]
face_ob.data.calc_loop_triangles()

bones_doc = []
for b in arm.data.bones:
    bones_doc.append({
        "name": b.name,
        "parent": b.parent.name if b.parent else None,
        "head": [round(v, 4) for v in b.head_local],
        "tail": [round(v, 4) for v in b.tail_local],
        "rotate_mode": "quaternion",
    })

attach = []
for o in sorted([o for o in bpy.data.objects if o.type == "EMPTY"], key=lambda o: o.name):
    p = o.matrix_world.translation
    attach.append({"name": o.name, "bone": o.parent_bone,
                   "position": [round(p.x, 4), round(p.y, 4), round(p.z, 4)]})

anims = []
for a in bpy.data.actions:
    rng = a.frame_range
    anims.append({"name": a.name, "frames": [round(rng[0], 1), round(rng[1], 1)],
                  "duration_s": round((rng[1] - rng[0]) / 30.0, 3), "fps": 30,
                  "loop": a.name in ("Poko_Idle", "Poko_Walk", "Poko_Run")})

textures = {}
for img in bpy.data.images:
    base = os.path.basename(img.filepath.replace("\\", "/")) if img.filepath else ""
    if not base or img.source != "FILE":
        continue
    textures[os.path.splitext(base)[0]] = {
        "file": "textures/" + base,
        "size": list(img.size),
        "colorspace": img.colorspace_settings.name,
    }

manifest = {
    "asset": {
        "name": "Poko",
        "style": "classic blocky R6",
        "version": "1.0",
        "target": "PokoX engine (Vulkan, OpenGL ES fallback, Windows 11 / Android 11+)",
        "source": "Poko.blend (Blender 5.3)",
    },
    "units": {"unit": "stud", "stud_in_blender_units": 1.0, "blender_scene_scale": 1.0},
    "orientation": {
        "export_up": "+Y",
        "export_forward": "+Z",
        "blender_up": "+Z",
        "blender_forward": "-Y",
        "right_handed": True,
        "root_at": "feet centre, origin (0,0,0)",
    },
    "dimensions": {
        "height": round(mx[2] - mn[2], 4),
        "width": round(mx[0] - mn[0], 4),
        "depth": round(mx[1] - mn[1], 4),
        "feet_z": mn[2],
        "torso_bottom_z": 2.0,
        "torso_top_z": 4.0,
        "head_bottom_z": 4.0,
        "head_top_z": round(mx[2], 4),
    },
    "parts": parts_doc,
    "face_decal": {
        "object": "Poko_Face",
        "bone": "Head",
        "triangles": len(face_ob.data.loop_triangles),
        "offset_from_head_surface": 0.0025,
        "uv_region": "full 0..1 of textures/face_default.png",
    },
    "triangles": {
        "body_parts": sum(p["triangles"] for p in parts_doc.values()),
        "face": len(face_ob.data.loop_triangles),
        "combined_export_mesh": len(body.data.loop_triangles),
        "budget": 3500,
    },
    "bones": bones_doc,
    "bone_count": len(bones_doc),
    "r6_joint_mapping": {
        "RootJoint": "Torso",
        "Neck": "Head",
        "Left Shoulder": "ArmL",
        "Right Shoulder": "ArmR",
        "Left Hip": "LegL",
        "Right Hip": "LegR",
    },
    "joint_pivots": {
        "Neck": [0.0, 0.0, 4.0],
        "Left Shoulder": [1.5, 0.0, 4.0],
        "Right Shoulder": [-1.5, 0.0, 4.0],
        "Left Hip": [0.5, 0.0, 2.0],
        "Right Hip": [-0.5, 0.0, 2.0],
    },
    "attachments": attach,
    "attachment_count": len(attach),
    "skinning": {
        "type": "rigid",
        "weights": "each body part 100% to its bone, single influence",
        "groups": {"Poko_Head": "Head", "Poko_Torso": "Torso", "Poko_ArmL": "ArmL",
                   "Poko_ArmR": "ArmR", "Poko_LegL": "LegL", "Poko_LegR": "LegR",
                   "Poko_Face": "Head"},
    },
    "textures": textures,
    "materials": {
        "Poko_Body": {"base_color": "#A3A2A5", "roughness": 0.7, "metallic": 0.0,
                      "texture": "textures/Poko_Body_BaseColor.png"},
        "Poko_Face": {"base_color_texture": "textures/face_default.png", "roughness": 0.7,
                      "metallic": 0.0,
                      "alpha": "transparent background, glTF alphaMode BLEND, backface culling on"},
    },
    "uv_layout": {
        "atlas": "textures/Poko_Body_BaseColor.png",
        "resolution": [1024, 1024],
        "origin": "top-left (x right, y down)",
        "units": "atlas pixels, [x0, y0, x1, y1]",
        "regions": ATLAS,
        "face_decal_uv": "Poko_Face uses the full 0..1 range of face_default.png (512x512)",
    },
    "animations": anims,
    "export": {
        "file": "export/Poko.glb",
        "format": "glTF 2.0 binary",
        "textures": "embedded PNG",
        "skinning": "GLTF skin, rigid weights",
        "compression_extensions": "none",
        "includes": ["Poko_Body (combined skinned mesh)", "Poko_Face (skinned decal)",
                     "Poko_Rig armature", "20 attachment nodes"],
    },
}

man_path = os.path.join(EXPORT, "Poko_Manifest.json")
with open(man_path, "w", encoding="utf-8") as fh:
    json.dump(manifest, fh, indent=2)
print("wrote", man_path)

# ------------------------------------------------------------------------ readme
readme = f"""POKO - classic blocky R6 character for PokoX
=============================================

Files
  Poko.blend                     editable source (Blender 5.3)
  export/Poko.glb                glTF 2.0 binary, embedded PNG, skinned, 4 animations
  export/Poko_Manifest.json      dimensions, bones, R6 map, attachments, UV, animations
  textures/Poko_Body_BaseColor.png  1024x1024 UV atlas, base colour #A3A2A5
  textures/face_default.png     512x512 transparent face decal
  scripts/                      build, texture, rig animation, export, verify scripts
  renders/                      verification screenshots

Character
  Six editable parts in collection "Poko": Poko_Head, Poko_Torso, Poko_ArmL,
  Poko_ArmR, Poko_LegL, Poko_LegR, plus the replaceable face decal Poko_Face.
  Head is a real 32-sided cylinder (radius 0.625, height 1.25) with a 0.31 stud
  bevel on both circular edges; torso 2x2x1, arms and legs 1x1x2 blocks with a
  0.05 stud bevel. Total height 5.25 studs, width 4 studs, depth 1.25 studs.

Rig
  Seven bones: Root > Torso > {{Head, ArmL, ArmR, LegL, LegR}}. Rigid weights,
  one influence per part. R6 mapping: RootJoint=Torso, Neck=Head,
  Left Shoulder=ArmL, Right Shoulder=ArmR, Left Hip=LegL, Right Hip=LegR.

Attachments
  20 bone-parented points: Hat, Hair, FaceFront, FaceCenter, Neck, BodyFront,
  BodyBack, WaistFront, WaistBack, WaistCenter, Left/Right Grip, Shoulder,
  Wrist, Knee, Ankle.

Animations (30 fps)
  Poko_Idle 0-60, Poko_Walk 0-30, Poko_Run 0-20, Poko_Wave 0-48.

Orientation
  Exported +Y up, +Z forward (Blender +Z up, -Y forward). Origin at the feet.
"""
readme_path = os.path.join(ROOT, "Poko_README.txt")
with open(readme_path, "w", encoding="utf-8") as fh:
    fh.write(readme)
print("wrote", readme_path)

bpy.ops.wm.save_as_mainfile(filepath=BLEND)
print("MANIFEST_OK")
