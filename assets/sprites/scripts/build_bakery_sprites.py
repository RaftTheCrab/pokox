"""Generate the Poko Bakery 2D sprite set.

Run: python assets/sprites/scripts/build_bakery_sprites.py

Writes into assets/sprites/bakery/: bun, bun icon, oven (lit and unlit),
sparkle, wide and tall backgrounds, and a preview contact sheet. All art is
drawn from signed distance fields at 4x and downsampled with Lanczos, so the
output is deterministic and needs no external image editor.
"""
import json
import math
import os

import numpy as np
from PIL import Image, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "bakery")
SS = 4
BG_SS = 2

COCOA = "#3A2317"
DOUGH_DARK = "#BE7C3C"
DOUGH = "#EFC07E"
DOUGH_LIGHT = "#FBE3B4"
GLAZE_DARK = "#8A3B0C"
GLAZE = "#D0711E"
GLAZE_LIGHT = "#F5A94F"
CREAM = "#FDF3DF"
STONE = "#E8DAC0"
STONE_LIGHT = "#F6EAD2"
STONE_DARK = "#BCA88A"
HEARTH = "#FF9A3C"
EMBER = "#FFC46B"

LIGHT = np.array([-0.44, -0.58, 0.69], dtype=np.float32)
LIGHT /= np.linalg.norm(LIGHT)


def hexc(h):
    return np.array([int(h[i:i + 2], 16) / 255.0 for i in (1, 3, 5)], dtype=np.float32)


def canvas(w, h):
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    px = (x + 0.5) / w * 2.0 - 1.0
    py = (y + 0.5) / h * 2.0 - 1.0
    return px, py, min(w, h) / 2.0


def cover(sd, pxper, soft=1.0):
    return np.clip(0.5 - sd * pxper / soft, 0.0, 1.0)


def sd_ellipse(px, py, cx, cy, rx, ry):
    qx = (px - cx) / rx
    qy = (py - cy) / ry
    return (np.sqrt(qx * qx + qy * qy) - 1.0) * min(rx, ry)


def sd_super(px, py, cx, cy, rx, ry, n=2.4):
    qx = np.abs((px - cx) / rx)
    qy = np.abs((py - cy) / ry)
    return ((qx ** n + qy ** n) ** (1.0 / n) - 1.0) * min(rx, ry)


def sd_box(px, py, cx, cy, hx, hy, r=0.0):
    qx = np.abs(px - cx) - hx + r
    qy = np.abs(py - cy) - hy + r
    return (np.hypot(np.maximum(qx, 0.0), np.maximum(qy, 0.0))
            + np.minimum(np.maximum(qx, qy), 0.0) - r)


def sd_arch(px, py, cx, bottom, spring, half_w):
    rect = sd_box(px, py, cx, (bottom + spring) * 0.5, half_w,
                  (bottom - spring) * 0.5)
    circ = np.hypot(px - cx, py - spring) - half_w
    circ = np.maximum(circ, py - spring)
    return np.minimum(rect, circ)


def sd_triangle(px, py, a, b, c):
    gx, gy = (a[0] + b[0] + c[0]) / 3.0, (a[1] + b[1] + c[1]) / 3.0

    def half(p, q):
        ex, ey = q[0] - p[0], q[1] - p[1]
        nx, ny = ey, -ex
        ln = math.hypot(nx, ny)
        nx, ny = nx / ln, ny / ln
        if (gx - p[0]) * nx + (gy - p[1]) * ny < 0.0:
            nx, ny = -nx, -ny
        return (px - p[0]) * nx + (py - p[1]) * ny

    return -np.minimum(np.minimum(half(a, b), half(b, c)), half(c, a))


def lambert(px, py, cx, cy, rx, ry, k=0.85):
    nx = (px - cx) / rx
    ny = (py - cy) / ry
    z = np.sqrt(np.clip(1.0 - nx * nx - ny * ny, 0.0, 1.0))
    norm = np.sqrt(nx * nx + (ny * k) ** 2 + z * z) + 1e-6
    lam = (nx * LIGHT[0] + ny * k * LIGHT[1] + z * LIGHT[2]) / norm
    return np.clip(lam * 0.5 + 0.5, 0.0, 1.0)


def radial(px, py, cx, cy, r, power=2.0):
    return np.clip(1.0 - np.hypot(px - cx, py - cy) / r, 0.0, 1.0) ** power


def blur(mask, radius):
    im = Image.fromarray((np.clip(mask, 0, 1) * 255).astype(np.uint8), "L")
    im = im.filter(ImageFilter.GaussianBlur(radius))
    return np.asarray(im, dtype=np.float32) / 255.0


class Layer:
    def __init__(self, rgb, a):
        self.rgb = rgb
        self.a = a

    def paint(self, rgb, a):
        src = np.clip(a, 0.0, 1.0)[..., None]
        dst = self.a[..., None]
        out = src + dst * (1.0 - src)
        self.rgb = np.where(out > 1e-6,
                            (np.clip(rgb, 0, 1) * src + self.rgb * dst * (1.0 - src))
                            / np.maximum(out, 1e-6),
                            0.0)
        self.a = out[..., 0]


def blank(w, h):
    return Layer(np.zeros((h, w, 3), np.float32), np.zeros((h, w), np.float32))


def ramp(lam, c0, c1, c2, mid=0.55):
    t = lam[..., None]
    lo = c0 + (c1 - c0) * np.clip(t / mid, 0, 1)
    hi = c1 + (c2 - c1) * np.clip((t - mid) / (1 - mid), 0, 1)
    return np.where(t < mid, lo, hi)


def downsample(layer, w, h):
    def resize(arr):
        im = Image.fromarray(np.ascontiguousarray(arr, dtype=np.float32), "F")
        return np.asarray(im.resize((w, h), Image.LANCZOS), dtype=np.float32)

    a = resize(layer.a)
    rgb = np.stack([resize(layer.rgb[..., i] * layer.a) for i in range(3)], -1)
    rgb = rgb / np.maximum(a[..., None], 1e-5)
    rgba = np.dstack([np.clip(rgb, 0, 1), np.clip(a, 0, 1)])
    return Image.fromarray((rgba * 255 + 0.5).astype(np.uint8), "RGBA")


def save(img, name):
    img.save(os.path.join(OUT, name))
    print("wrote assets/sprites/bakery/" + name)


SEEDS = [(-0.40, -0.28, 0.45), (-0.14, -0.38, -0.30), (0.14, -0.36, 0.85),
         (0.39, -0.24, -0.60), (0.29, -0.04, 0.20), (0.02, 0.00, -0.40),
         (-0.27, -0.06, 1.10), (-0.50, -0.12, -0.90), (0.50, -0.10, 0.70)]


def draw_bun(w, h, seeds=SEEDS, shadow=True, detail=1.0, out=None):
    px, py, pxper = canvas(w, h)
    lay = blank(w, h)

    if shadow:
        m = blur(cover(sd_ellipse(px, py, 0, 0.60, 0.62, 0.10), pxper), h * 0.020)
        lay.paint(np.broadcast_to(hexc(COCOA), lay.rgb.shape), m * 0.24)

    body = np.maximum(sd_super(px, py, 0.0, 0.0, 0.86, 0.55, 2.5), py - 0.545)

    stroke = 0.030 * detail
    lay.paint(np.broadcast_to(hexc(COCOA), lay.rgb.shape),
              cover(body - stroke, pxper, 0.8))

    lam = lambert(px, py, 0.0, 0.0, 0.92, 0.64)
    lay.paint(ramp(lam, hexc(DOUGH_DARK), hexc(DOUGH), hexc(DOUGH_LIGHT)),
              cover(body, pxper))

    crust = (cover(body + 0.012, pxper) - cover(body + 0.070, pxper)) \
        * np.clip(0.9 - lam, 0, 1)
    lay.paint(np.broadcast_to(hexc(DOUGH_DARK) * 0.92, lay.rgb.shape), crust * 0.55)

    glaze = sd_ellipse(px, py, 0.0, -0.22, 0.68, 0.34)
    for dx, dy, rx, ry in ((-0.40, 0.00, 0.095, 0.130),
                           (-0.16, 0.08, 0.085, 0.115),
                           (0.12, 0.04, 0.100, 0.160),
                           (0.38, -0.02, 0.085, 0.120)):
        glaze = np.minimum(glaze, sd_ellipse(px, py, dx, dy, rx, ry))
    glaze = np.maximum(glaze, body + 0.014)

    lay.paint(np.broadcast_to(hexc(COCOA), lay.rgb.shape), cover(glaze - 0.009, pxper, 0.8))

    gl = lambert(px, py, -0.02, -0.20, 0.76, 0.42, 0.65)
    lay.paint(ramp(gl, hexc(GLAZE_DARK), hexc(GLAZE), hexc(GLAZE_LIGHT), 0.48),
              cover(glaze, pxper))

    rim = (cover(glaze + 0.006, pxper) - cover(glaze + 0.020, pxper)) \
        * np.clip(gl * 1.6 - 0.55, 0, 1)
    lay.paint(np.broadcast_to(hexc(GLAZE_LIGHT) * 1.08, lay.rgb.shape), rim * 0.95)

    fold = (radial(px, py, -0.02, 0.12, 0.42, 1.5)
            * np.clip(1.0 - np.abs(py - 0.10) / 0.06, 0, 1)
            * np.clip(1.0 - np.abs(px) / 0.42, 0, 1)
            * cover(glaze, pxper))
    lay.paint(np.broadcast_to(hexc(GLAZE_DARK), lay.rgb.shape), fold * 0.16)

    spec = radial(px, py, -0.26, -0.34, 0.20, 2.2) * cover(glaze, pxper)
    lay.paint(np.broadcast_to(hexc("#FFEDCB"), lay.rgb.shape), spec * 0.8)
    spec2 = radial(px, py, 0.22, -0.36, 0.09, 2.8) * cover(glaze, pxper)
    lay.paint(np.broadcast_to(hexc("#FFEDCB"), lay.rgb.shape), spec2 * 0.6)

    for sx, sy, ang in seeds:
        ca, sa = math.cos(ang), math.sin(ang)
        lx = (px - sx) * ca + (py - sy) * sa
        ly = -(px - sx) * sa + (py - sy) * ca
        sd = sd_ellipse(lx, ly, 0.0, 0.0, 0.048, 0.026)
        sm = blur(cover(sd, pxper), h * 0.0018)
        lay.paint(np.broadcast_to(hexc(COCOA), lay.rgb.shape), sm * 0.40)
        lay.paint(np.broadcast_to(hexc(CREAM), lay.rgb.shape), cover(sd, pxper))
        hl = radial(lx, ly, -0.010, -0.008, 0.028, 2.0)
        lay.paint(np.broadcast_to(hexc("#FFFFFF"), lay.rgb.shape),
                  hl * cover(sd, pxper) * 0.55)

    edge = (cover(body, pxper) - cover(body + 0.014, pxper)) * np.clip(lam * 1.6 - 0.72, 0, 1)
    lay.paint(np.broadcast_to(hexc(DOUGH_LIGHT), lay.rgb.shape), edge * 0.75)

    return downsample(lay, out or (w // SS), out or (h // SS))


def draw_oven(w, h, lit=True, out=None):
    px, py, pxper = canvas(w, h)
    lay = blank(w, h)

    body = sd_arch(px, py, 0.0, 0.58, -0.04, 0.72)

    lay.paint(np.broadcast_to(hexc(COCOA), lay.rgb.shape),
              cover(body - 0.032, pxper, 0.8))

    lam = lambert(px, py, -0.10, -0.10, 0.95, 0.95, 0.9)
    stone = ramp(lam, hexc(STONE_DARK), hexc(STONE), hexc(STONE_LIGHT), 0.5)
    stone_cov = cover(body, pxper)

    by = (py + 0.80) / 0.19
    row = np.floor(by)
    bx = (px + np.where(row % 2 == 1, 0.16, 0.0)) / 0.32
    col = np.floor(bx)
    joint = np.maximum(np.abs(bx - col - 0.5) * 2.0, np.abs(by - row - 0.5) * 2.0)
    joints = np.clip((joint - 0.90) / 0.06, 0.0, 1.0) * stone_cov

    tint = np.sin(col * 12.9898 + row * 78.233) * 43758.5453
    tint = (tint - np.floor(tint)) * 0.10 - 0.05
    stone = np.clip(stone * (1.0 + tint[..., None]), 0.0, 1.0)
    lay.paint(stone, stone_cov)
    lay.paint(np.broadcast_to(hexc(STONE_DARK) * 0.9, lay.rgb.shape), joints * 0.6)

    door = sd_arch(px, py, 0.0, 0.58, 0.20, 0.36)
    lay.paint(np.broadcast_to(hexc(STONE_LIGHT), lay.rgb.shape),
              cover(door - 0.048, pxper))
    lay.paint(np.broadcast_to(hexc(STONE_DARK), lay.rgb.shape),
              cover(door - 0.020, pxper) * cover(door, pxper) * 0.5)
    lay.paint(np.broadcast_to(hexc(COCOA), lay.rgb.shape),
              cover(door - 0.014, pxper, 0.8))

    inner = door - 0.014
    inside = np.clip((0.60 - py), 0.0, 1.0)
    if lit:
        dark = hexc("#180B05") + (hexc("#43200D") - hexc("#180B05")) * inside[..., None]
    else:
        dark = hexc("#211913") + (hexc("#31261D") - hexc("#211913")) * inside[..., None]
    lay.paint(dark, cover(inner, pxper))

    if lit:
        glow = radial(px, py, 0.0, 0.50, 0.60, 1.8)
        lay.paint(np.broadcast_to(hexc(HEARTH), lay.rgb.shape),
                  glow * cover(inner, pxper) * 0.9)

        for cx, cy, r in ((-0.15, 0.47, 0.065), (0.02, 0.49, 0.078),
                          (0.17, 0.46, 0.055)):
            lay.paint(np.broadcast_to(hexc(EMBER), lay.rgb.shape),
                      radial(px, py, cx, cy, r, 1.2) * cover(inner, pxper))

        for fx, fh, fw in ((-0.05, 0.30, 0.075), (0.10, 0.34, 0.055)):
            tri = sd_triangle(px, py, (fx, 0.50 - fh), (fx - fw, 0.46), (fx + fw, 0.46))
            flame = np.minimum(tri, sd_ellipse(px, py, fx, 0.47, fw, fw * 0.75))
            flame = np.maximum(flame, inner + 0.012)
            halo = blur(cover(flame, pxper), h * 0.012)
            lay.paint(np.broadcast_to(hexc(HEARTH), lay.rgb.shape), halo * 0.60)
            lay.paint(np.broadcast_to(hexc(EMBER), lay.rgb.shape),
                      cover(flame, pxper) * 0.95)
            core = np.minimum(tri + fw * 0.45,
                              sd_ellipse(px, py, fx, 0.49, fw * 0.45, fw * 0.45))
            lay.paint(np.broadcast_to(hexc("#FFF1C9"), lay.rgb.shape),
                      cover(core, pxper) * 0.9)

    lip = (cover(body + 0.010, pxper) - cover(body + 0.026, pxper)) \
        * np.clip(lam * 1.35 - 0.42, 0, 1)
    lay.paint(np.broadcast_to(hexc(STONE_LIGHT) * 1.04, lay.rgb.shape), lip * 0.65)

    shade = blur(cover(sd_ellipse(px, py, 0.0, 0.62, 0.78, 0.10), pxper), h * 0.016)
    lay.paint(np.broadcast_to(hexc(COCOA), lay.rgb.shape), shade * 0.20)

    return downsample(lay, out or (w // SS), out or (h // SS))


def draw_sparkle(w, h, out=None):
    px, py, pxper = canvas(w, h)
    lay = blank(w, h)
    r = np.hypot(px, py)
    theta = np.arctan2(py, px)
    shape = 0.055 + 0.945 * np.abs(np.cos(2 * theta)) ** 6.0
    star = (r - 0.66 * shape) * 0.45

    glow = radial(px, py, 0.0, 0.0, 0.90, 2.6)
    lay.paint(np.broadcast_to(hexc(GLAZE_LIGHT), lay.rgb.shape), glow * 0.55)
    lay.paint(np.broadcast_to(hexc("#FFE9C2"), lay.rgb.shape),
              radial(px, py, 0.0, 0.0, 0.30, 2.0) * 0.45)
    lay.paint(np.broadcast_to(hexc(CREAM), lay.rgb.shape), cover(star, pxper))
    lay.paint(np.broadcast_to(hexc("#FFFFFF"), lay.rgb.shape),
              cover(star - 0.016, pxper) * 0.6)

    for cx, cy, cr in ((-0.56, -0.44, 0.050), (0.60, -0.36, 0.038),
                       (0.48, 0.56, 0.045), (-0.62, 0.48, 0.032)):
        lay.paint(np.broadcast_to(hexc(GLAZE_LIGHT), lay.rgb.shape),
                  radial(px, py, cx, cy, cr * 2.6, 2.0) * 0.55)
        lay.paint(np.broadcast_to(hexc(CREAM), lay.rgb.shape),
                  cover(sd_ellipse(px, py, cx, cy, cr, cr), pxper))

    return downsample(lay, out or (w // SS), out or (h // SS))


def draw_background(w, h):
    px, py, pxper = canvas(w, h)
    lay = blank(w, h)
    unit = min(w, h)
    u = px * w / unit
    v = py * h / unit

    def yv(frac):
        return (2.0 * frac - 1.0) * h / unit

    yfrac = np.clip((py + 1.0) * 0.5, 0.0, 1.0)

    wall_top = hexc("#FCF0DC")
    wall_bottom = hexc("#EFD0A6")
    lay.paint(wall_top + (wall_bottom - wall_top) * yfrac[..., None],
              np.ones((h, w), np.float32))

    stripe = 0.5 + 0.5 * np.cos(u * math.pi * 2.0 / (0.11 * w / unit / 1.78))
    lay.paint(np.broadcast_to(hexc("#D7B183"), (h, w, 3)), stripe * 0.05)

    glow = radial(u, v, 0.0, yv(0.42), 1.10, 1.5)
    lay.paint(np.broadcast_to(hexc("#FFF4DC"), (h, w, 3)), glow * 0.34)

    niche = sd_arch(u, v, 0.0, yv(0.755), yv(0.34), 0.30 * w / unit)
    lay.paint(np.broadcast_to(hexc("#F2DCB6"), (h, w, 3)),
              cover(niche + 0.10, pxper) * 0.55)
    lay.paint(np.broadcast_to(hexc("#FFF7E4"), (h, w, 3)),
              cover(niche, pxper) * 0.60)
    lay.paint(np.broadcast_to(hexc("#DDBF93"), (h, w, 3)),
              (cover(niche + 0.012, pxper) - cover(niche + 0.040, pxper)) * 0.45)

    counter = sd_box(u, v, 0.0, yv(0.89), 1.4 * w / unit, 0.11 * h / unit)
    wood_lam = lambert(u, v, 0.0, yv(0.74), 2.0, 0.4, 0.9)
    wood = ramp(wood_lam, hexc("#8A5227"), hexc("#B4713A"), hexc("#CE8C4E"), 0.55)
    lay.paint(wood, cover(counter, pxper))
    lip_y = yv(0.783)
    lay.paint(np.broadcast_to(hexc("#E0A468"), (h, w, 3)),
              cover(sd_box(u, v, 0.0, lip_y, 1.4 * w / unit, 0.014 * h / unit, 0.004),
                    pxper) * 0.85)
    grain = 0.5 + 0.5 * np.sin(v * 78.0 + np.sin(u * 5.0) * 1.6)
    lay.paint(np.broadcast_to(hexc("#7A4622"), (h, w, 3)),
              grain * cover(counter, pxper) * 0.07)
    lay.paint(np.broadcast_to(hexc("#6B3B1B"), (h, w, 3)),
              cover(sd_box(u, v, 0.0, yv(0.972), 1.4 * w / unit, 0.012, 0.004),
                    pxper) * 0.4)

    shelf_y = yv(0.315)
    shelf_x = 0.72 * w / unit
    half = 0.20 * w / unit
    for sx in (-shelf_x, shelf_x):
        bar = sd_box(u, v, sx, shelf_y, half, 0.018, 0.009)
        lay.paint(np.broadcast_to(hexc(COCOA), (h, w, 3)),
                  blur(cover(sd_box(u, v, sx, shelf_y + 0.030, half * 0.95, 0.012),
                             pxper), unit * 0.006) * 0.16)
        lay.paint(np.broadcast_to(hexc("#8B5A2B"), (h, w, 3)),
                  cover(bar, pxper) * 0.85)
        lay.paint(np.broadcast_to(hexc("#C58F55"), (h, w, 3)),
                  cover(sd_box(u, v, sx, shelf_y - 0.012, half * 0.98, 0.005, 0.002),
                        pxper) * 0.6)
        for bx in (-0.105, 0.0, 0.105):
            loaf = sd_ellipse(u, v, sx + bx, shelf_y - 0.068, 0.072, 0.050)
            lay.paint(np.broadcast_to(hexc(COCOA), (h, w, 3)),
                      blur(cover(loaf, pxper), unit * 0.006) * 0.13)
            lay.paint(np.broadcast_to(hexc(DOUGH_DARK), (h, w, 3)),
                      cover(loaf, pxper) * 0.42)
            lay.paint(np.broadcast_to(hexc(DOUGH_LIGHT), (h, w, 3)),
                      cover(loaf - 0.012, pxper) * 0.26)
            for k in (-0.030, 0.030):
                lay.paint(np.broadcast_to(hexc("#8C5A2C"), (h, w, 3)),
                          cover(sd_ellipse(u, v, sx + bx + k, shelf_y - 0.080, 0.016, 0.007),
                                pxper) * 0.5)

    vig = 1.0 - (np.hypot(px * 0.88, py * 0.82) ** 2.4) * 0.30
    lay.rgb = np.clip(lay.rgb * np.clip(vig, 0.6, 1.0)[..., None], 0.0, 1.0)

    rng = np.random.default_rng(20261205)
    grain = rng.normal(0.0, 1.0, (h, w)).astype(np.float32)
    lay.rgb = np.clip(lay.rgb + grain[..., None] * 0.005, 0.0, 1.0)

    return downsample(lay, w // BG_SS, h // BG_SS).convert("RGB")


def build():
    os.makedirs(OUT, exist_ok=True)
    bun = draw_bun(512 * SS, 512 * SS, out=512)
    icon = draw_bun(256 * SS, 256 * SS, seeds=SEEDS[1:7], shadow=False,
                    detail=1.5, out=256).resize((64, 64), Image.LANCZOS)
    oven_on = draw_oven(512 * SS, 512 * SS, lit=True, out=512)
    oven_off = draw_oven(512 * SS, 512 * SS, lit=False, out=512)
    spark = draw_sparkle(256 * SS, 256 * SS, out=256)
    wide = draw_background(1600 * BG_SS, 900 * BG_SS)
    tall = draw_background(900 * BG_SS, 1600 * BG_SS)

    save(bun, "bun.png")
    save(icon, "bun_icon.png")
    save(oven_on, "oven.png")
    save(oven_off, "oven_unlit.png")
    save(spark, "sparkle.png")
    save(wide, "background_wide.png")
    save(tall, "background_tall.png")

    sheet = wide.resize((1200, 675), Image.LANCZOS).convert("RGBA")
    for img, cx, cy, s in ((oven_on, 0.235, 0.60, 0.44), (bun, 0.5, 0.46, 0.50),
                           (spark, 0.70, 0.31, 0.16)):
        sprite = img.resize((int(1200 * s), int(1200 * s)), Image.LANCZOS)
        sheet.alpha_composite(sprite, (int(1200 * cx - sprite.width / 2),
                                       int(675 * cy - sprite.height / 2)))
    sheet.alpha_composite(icon.resize((128, 128), Image.LANCZOS), (1200 - 176, 40))
    sheet.convert("RGB").save(os.path.join(OUT, "preview.png"))
    print("wrote assets/sprites/bakery/preview.png")

    manifest = {
        "asset": {
            "name": "Poko Bakery",
            "style": "storybook pastry, soft-shaded 2D",
            "version": "1.0",
            "generator": "assets/sprites/scripts/build_bakery_sprites.py",
            "rule": "assets/rules/bakery_click.mute",
        },
        "palette": {
            "cocoa": COCOA, "dough_dark": DOUGH_DARK, "dough": DOUGH,
            "dough_light": DOUGH_LIGHT, "glaze_dark": GLAZE_DARK,
            "glaze": GLAZE, "glaze_light": GLAZE_LIGHT, "cream": CREAM,
            "sage": "#C6D0BA", "hearth": HEARTH,
        },
        "sprites": {
            "bun.png": {"size": [512, 512], "use": "click target; press scale 0.94 over 90 ms"},
            "bun_icon.png": {"size": [64, 64], "use": "bun counter glyph"},
            "oven.png": {"size": [512, 512], "use": "owned oven, level >= 1"},
            "oven_unlit.png": {"size": [512, 512], "use": "first upgrade offer, level == 0"},
            "sparkle.png": {"size": [256, 256], "use": "one-shot hit burst, 220 ms"},
            "background_wide.png": {"size": [1600, 900], "use": "16:9 shell and desktop"},
            "background_tall.png": {"size": [900, 1600], "use": "9:16 phone, counter anchors the bottom"},
        },
        "anchor": {
            "bun": "centre, contact shadow baked in at y +0.60",
            "oven": "base at y +0.63 on the canvas",
            "background": "counter lip at 78% height, niche centre clear for the bun",
        },
    }
    with open(os.path.join(OUT, "manifest.json"), "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")
    print("wrote assets/sprites/bakery/manifest.json")


if __name__ == "__main__":
    build()
