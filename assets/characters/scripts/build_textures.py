"""Generate Poko's texture atlas and the default face decal.

Run: blender -b --factory-startup -P scripts/build_textures.py

Writes textures/Poko_Body_BaseColor.png (1024x1024, the UV atlas base) and
textures/face_default.png (512x512 RGBA, transparent around the features).
"""
import os
import bpy
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TEX = os.path.join(ROOT, "textures")
os.makedirs(TEX, exist_ok=True)

BODY_HEX = "#A3A2A5"
BODY_RGB = tuple(int(BODY_HEX[i:i + 2], 16) / 255.0 for i in (1, 3, 5))


def new_image(name, w, h, alpha=False):
    img = bpy.data.images.new(name, width=w, height=h, alpha=alpha)
    img.colorspace_settings.name = "sRGB"
    return img


def save(img, path):
    img.filepath_raw = path
    img.file_format = "PNG"
    img.save()
    print("wrote", path, img.size[:])


# ---------------------------------------------------------------- body atlas
size = 1024
body = new_image("Poko_Body_BaseColor", size, size)
buf = np.zeros((size, size, 4), dtype=np.float32)
buf[:, :, 0] = BODY_RGB[0]
buf[:, :, 1] = BODY_RGB[1]
buf[:, :, 2] = BODY_RGB[2]
buf[:, :, 3] = 1.0
body.pixels = buf.ravel()
save(body, os.path.join(TEX, "Poko_Body_BaseColor.png"))

# ---------------------------------------------------------------- face decal
S = 512
yy, xx = np.mgrid[0:S, 0:S].astype(np.float32)
u = xx / (S - 1)
v = yy / (S - 1)  # numpy row 0 is the image top when flipped on save

alpha = np.zeros((S, S), dtype=np.float32)


def sd_ellipse(cx, cy, rx, ry):
    return np.sqrt(((u - cx) / rx) ** 2 + ((v - cy) / ry) ** 2) - 1.0


def cover(sd, soft=0.004):
    """smooth 1px edge from a normalised distance field"""
    return np.clip(0.5 - sd / soft, 0.0, 1.0)


# drawn from the Face Decal panel in uv.png: the ink box (eyes plus grin) is 0.80
# as wide as it is tall, each eye is 1.8 times as tall as it is wide, and the grin
# is a shallow thick arc whose ends curl up past horizontal, leaving a wide clear
# gap under the eyes. These are that panel's proportions scaled to this decal.
def sd_face(px, py, rx, ry):
    return np.sqrt(((u - px) / rx) ** 2 + ((v - py) / ry) ** 2) - 1.0


for ex in (0.3513, 0.6507):
    alpha = np.maximum(alpha, cover(sd_face(ex, 0.2027, 0.0603, 0.1166)))

# one wide grin: shallow arc opening upward, round ends
scx, scy, rad, thick = 0.5010, 0.5787, 0.3027, 0.0344
arc_half = 1.395
band = np.abs(np.hypot(u - scx, v - scy) - rad) - thick
ang = np.arctan2(v - scy, u - scx)
arc = np.abs((ang - 0.5 * np.pi + np.pi) % (2 * np.pi) - np.pi)
band = np.where(arc < arc_half, band, 1.0)
for a in (0.5 * np.pi - arc_half, 0.5 * np.pi + arc_half):
    cx, cy = scx + rad * np.cos(a), scy + rad * np.sin(a)
    band = np.minimum(band, np.hypot(u - cx, v - cy) - thick)
alpha = np.maximum(alpha, cover(band))


face = new_image("Poko_Face_Default", S, S, alpha=True)
fbuf = np.zeros((S, S, 4), dtype=np.float32)
fbuf[:, :, 0] = 0.055
fbuf[:, :, 1] = 0.052
fbuf[:, :, 2] = 0.060
fbuf[:, :, 3] = alpha
face.pixels = fbuf[::-1].ravel()  # bpy buffers start at the bottom row
save(face, os.path.join(TEX, "face_default.png"))
