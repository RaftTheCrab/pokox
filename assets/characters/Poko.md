# Poko — the PokoX player character

Poko is PokoX's own default player character: an original blocky R6 avatar built from
scratch in Blender 5.3 for this project. It is not derived from, and does not contain,
any third-party character mesh, texture or rig. The BoyR6 and BlockyR6 study rigs that
earlier drafts of these documents described were reference material only; they have
been removed from the tree and are no longer part of the asset pipeline.

- Source: `Poko.blend` (Blender 5.3), collection `Poko`.
- Interchange: `export/Poko.glb` (glTF 2.0 binary, embedded PNG textures, skinned).
- Manifest: `export/Poko_Manifest.json` — dimensions, bones, R6 map, attachments, UV, clips.
- Style: classic blocky R6, six parts plus a replaceable face decal, neutral grey `#A3A2A5`.
- Units: studs. 1 stud = 1 Blender unit; the character is 5.25 studs tall.
- Orientation: Blender +Z up / -Y forward; exported +Y up / +Z forward, origin at the feet.

## Parts

| Part | Size (studs, X×Y×Z) | Bone | Triangles |
|---|---|---|---|
| `Poko_Head` | 1.25 × 1.25 × 1.25 | `Head` | 892 |
| `Poko_Torso` | 2 × 1 × 2 | `Torso` | 188 |
| `Poko_ArmL` | 1 × 1 × 2 | `ArmL` | 188 |
| `Poko_ArmR` | 1 × 1 × 2 | `ArmR` | 188 |
| `Poko_LegL` | 1 × 1 × 2 | `LegL` | 188 |
| `Poko_LegR` | 1 × 1 × 2 | `LegR` | 188 |
| `Poko_Face` | decal patch on the head | `Head` | 392 |

Total 2224 triangles. Overall size 4 wide × 1.25 deep × 5.25 tall studs; the torso
occupies Z 2–4, the head Z 4–5.25, the legs sit on Z 0.

The head is a real 32-sided cylinder (radius 0.625, height 1.25) with a 0.31-stud bevel
on both circular edges, so its flat front band runs Z 4.31–4.93. Arms, legs and torso are
blocks with a 0.05-stud bevel. Shading is smooth with sharp-angle splits at 40°.

## Face

`textures/face_default.png` is a 512×512 transparent decal that covers the whole
`Poko_Face` patch. The patch sits 0.0025 studs off the head surface and wraps ±28° of
the head, mapping UV 1:1 so the drawing keeps its shape on the curve. This puts the
face at roughly 41% of head height and 31% of head width, the largest the head's flat
band allows without the grin bending over the bevels.

The drawing is measured from the face panel of `uv.png`, scaled to this decal:

| Feature | `uv.png` panel | Decal (512 px) |
|---|---|---|
| Ink box (eyes + grin) | 171 × 213 px, 0.80 w/h | 339 × 423 px |
| Each eye | 31 × 60 px, centres 35% / 65% across | 62 × 119 px |
| Eye centres from ink top | 13.9% | 59 px |
| Grin | 339 px wide, 82 px deep, ends curled past horizontal | 339 × 162 px |
| Gap under the eyes | 34% of ink height | 143 px |

Eyes are ellipses 1.92 times taller than wide; the grin is one arc of a circle
(radius 0.303 of the decal, stroke half-width 0.034, half-angle 1.395 rad) with round
ends. Redraw it in `scripts/build_textures.py`; the numbers above are the only dials.

## Rig and R6 mapping

Seven bones, rigid weights, one influence per part: `Root > Torso > {Head, ArmL, ArmR,
LegL, LegR}`.

| R6 joint | Poko |
|---|---|
| RootJoint | `Torso` |
| Neck | `Head` |
| Left Shoulder / Right Shoulder | `ArmL` / `ArmR` |
| Left Hip / Right Hip | `LegL` / `LegR` |

Twenty bone-parented attachments: Hat, Hair, FaceFront, FaceCenter, Neck, BodyFront,
BodyBack, WaistFront, WaistBack, WaistCenter, Left/Right Grip, Left/Right Shoulder,
Left/Right Wrist, Left/Right Knee, Left/Right Ankle. The visible face is on the Blender
-Y side, which the exporter turns into +Z forward; the manifest lists attachment
positions in Blender coordinates, so `FaceFrontAttachment` reads `(0, -0.625, 4.72)`.

## Animations (30 fps)

| Clip | Frames | Duration | Loops |
|---|---|---|---|
| `Poko_Idle` | 0–60 | 2.0 s | yes |
| `Poko_Walk` | 0–30 | 1.0 s | yes |
| `Poko_Run` | 0–20 | 0.667 s | yes |
| `Poko_Wave` | 0–48 | 1.6 s | no |

## Textures

`textures/Poko_Body_BaseColor.png` is a 1024×1024 colour atlas for the six body parts
(base colour `#A3A2A5`, unlit-neutral so engine lighting controls the look).
`textures/face_default.png` is the face decal described above and is embedded in the
GLB. Both are generated, not hand-painted.

## Scripts

| Script | Role |
|---|---|
| `scripts/build_textures.py` | draws the body atlas and the face decal |
| `scripts/build_poko.py` | builds all parts, rig, attachments and the face patch; saves `Poko.blend` |
| `scripts/animate_poko.py` | authors the four clips |
| `scripts/export_poko.py` | writes `export/Poko.glb` and `export/Poko_Manifest.json` |
| `scripts/render_views.py` | renders the 14 verification images into `renders/` |
| `scripts/verify_poko.py` | checks parts, bounds, bevels, rig, weights, attachments, UV overlap and the face patch |
| `scripts/verify_glb.py` | re-imports the GLB and compares it against the blend |

Rebuild everything from `assets/characters/`:

```bash
BLENDER="C:/Program Files/Blender Foundation/Blender 5.3/blender.exe"
"$BLENDER" -b --factory-startup -P scripts/build_textures.py
"$BLENDER" -b --factory-startup -P scripts/build_poko.py
"$BLENDER" -b -P scripts/animate_poko.py
"$BLENDER" -b -P scripts/render_views.py
"$BLENDER" -b -P scripts/export_poko.py
"$BLENDER" -b -P scripts/verify_poko.py
"$BLENDER" -b -P scripts/verify_glb.py
```

The last two print `ALL CHECKS PASSED (2224 triangles)` and `ROUND TRIP PASSED`.
Regenerating overwrites `Poko.blend`, `Poko.blend1`, both textures, all renders and the
export.

## Status

Finished, closed 2026-11-29. `scripts/verify_poko.py` prints `ALL CHECKS PASSED
(2224 triangles)` and `scripts/verify_glb.py` prints `ROUND TRIP PASSED` against
the checked-in `Poko.blend` and `export/Poko.glb`. Clothing, face packs and NPC
rigs are not in this tree yet.

The runtime half landed on 2026-11-29 (AST-04): `poko_glb2pmes
export/Poko.glb Poko.pmes` converts the export into the engine's own PMES v2
mesh, and `Poko.pmes` next to this file is that output — 1543 vertices, 2224
triangles, 22342 bytes (11.9% of the 187988-byte GLB), max quantization error
0.00062 studs. Nothing loads it yet: PokoX will read PokoMesh + KTX2 chunks from
a signed `.pkx`, and there is no windowed client binary, so the demo still keeps
its placeholder avatar. PMES vertices carry position and normal only, so the
face decal has no UVs until a v3 vertex format exists, and the four animation
clips are not imported.

## Rights

Poko, its rig, textures and animations are original work created for PokoX and owned by
the project. `uv.png` and `reference.webp` in this folder are internal art direction
(the target look and the UV layout), not sources to redistribute.
