POKO - classic blocky R6 character for PokoX
=============================================

Full specification: Poko.md in this folder (parts, rig, face decal, attachments,
clips, script order, verification and rights).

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
  Seven bones: Root > Torso > {Head, ArmL, ArmR, LegL, LegR}. Rigid weights,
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
