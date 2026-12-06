"""Generate the Poko Bakery 2D sprite set.

Run: python assets/sprites/scripts/build_bakery_sprites.py

Writes into assets/sprites/bakery/:

  painted art   bun, bun icon, oven (lit and unlit), sparkle, wide and tall
                backgrounds, and a preview contact sheet
  ui chrome     nine-slice panel, HUD bar, button (idle + pressed), tabs
                (active + idle), shelf tray, progress track and fill

All art is drawn from signed distance fields at 4x and downsampled with
Lanczos, so the output is deterministic and needs no external image editor
or fonts. The chrome sprites keep every corner, border, bevel and sheen
inside their nine-slice insets so the stretched centre is always a flat
fill and never smears a gradient.

The manifest is emitted from the same constants so the palette and insets in
`manifest.json` can never drift from what the PNGs actually contain.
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

# Palette. The generator is the single source of truth; the manifest copies it.
COCOA = "#3A2317"
COCOA_SOFT = "#5A3A26"
DOUGH_DARK = "#BE7C3C"
DOUGH = "#EFC07E"
DOUGH_LIGHT = "#FBE3B4"
GLAZE_DARK = "#8A3B0C"
GLAZE = "#D0711E"
GLAZE_LIGHT = "#F5A94F"
CREAM = "#FDF3DF"
CREAM_DEEP = "#F3E2C3"
STONE = "#E8DAC0"
STONE_LIGHT = "#F6EAD2"
STONE_DARK = "#BCA88A"
WOOD = "#6E3F1E"
WOOD_LIGHT = "#8E5A30"
WOOD_DEEP = "#4A2812"
HEARTH = "#FF9A3C"
EMBER = "#FFC46B"
INK = "#2A1710"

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

    def flat(self, color, a):
        self.paint(np.broadcast_to(hexc(color), self.rgb.shape), a)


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


# ---------------------------------------------------------------------------
# Painted art
# ---------------------------------------------------------------------------

SEEDS = [(-0.40, -0.28, 0.45), (-0.14, -0.38, -0.30), (0.14, -0.36, 0.85),
         (0.39, -0.24, -0.60), (0.29, -0.04, 0.20), (0.02, 0.00, -0.40),
         (-0.27, -0.06, 1.10), (-0.50, -0.12, -0.90), (0.50, -0.10, 0.70)]


def draw_bun(w, h, seeds=SEEDS, shadow=True, detail=1.0, out=None):
    px, py, pxper = canvas(w, h)
    lay = blank(w, h)

    if shadow:
        m = blur(cover(sd_ellipse(px, py, 0, 0.60, 0.62, 0.10), pxper), h * 0.020)
        lay.flat(COCOA, m * 0.24)

    body = np.maximum(sd_super(px, py, 0.0, 0.0, 0.86, 0.55, 2.5), py - 0.545)

    stroke = 0.030 * detail
    lay.flat(COCOA, cover(body - stroke, pxper, 0.8))

    lam = lambert(px, py, 0.0, 0.0, 0.92, 0.64)
    lay.paint(ramp(lam, hexc(DOUGH_DARK), hexc(DOUGH), hexc(DOUGH_LIGHT)),
              cover(body, pxper))

    crust = (cover(body + 0.012, pxper) - cover(body + 0.070, pxper)) \
        * np.clip(0.9 - lam, 0, 1)
    lay.paint(np.broadcast_to(hexc(DOUGH_DARK) * 0.92, lay.rgb.shape), crust * 0.55)

    # Crown crease: a soft darker valley across the top third so the bun
    # reads as a baked dome rather than a flat disc.
    crease = np.clip(1.0 - np.abs(py + 0.30 - 0.08 * np.cos(px * 2.4)) / 0.055, 0, 1)
    crease = crease * np.clip(1.0 - np.abs(px) / 0.62, 0, 1) * cover(body + 0.02, pxper)
    lay.flat(DOUGH_DARK, blur(crease, h * 0.004) * 0.35)

    glaze = sd_ellipse(px, py, 0.0, -0.22, 0.68, 0.34)
    for dx, dy, rx, ry in ((-0.40, 0.00, 0.095, 0.130),
                           (-0.16, 0.08, 0.085, 0.115),
                           (0.12, 0.04, 0.100, 0.160),
                           (0.38, -0.02, 0.085, 0.120)):
        glaze = np.minimum(glaze, sd_ellipse(px, py, dx, dy, rx, ry))
    glaze = np.maximum(glaze, body + 0.014)

    lay.flat(COCOA, cover(glaze - 0.009, pxper, 0.8))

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
    lay.flat(GLAZE_DARK, fold * 0.16)

    spec = radial(px, py, -0.26, -0.34, 0.20, 2.2) * cover(glaze, pxper)
    lay.flat("#FFEDCB", spec * 0.8)
    spec2 = radial(px, py, 0.22, -0.36, 0.09, 2.8) * cover(glaze, pxper)
    lay.flat("#FFEDCB", spec2 * 0.6)

    for sx, sy, ang in seeds:
        ca, sa = math.cos(ang), math.sin(ang)
        lx = (px - sx) * ca + (py - sy) * sa
        ly = -(px - sx) * sa + (py - sy) * ca
        sd = sd_ellipse(lx, ly, 0.0, 0.0, 0.048, 0.026)
        sm = blur(cover(sd, pxper), h * 0.0018)
        lay.flat(COCOA, sm * 0.40)
        lay.flat(CREAM, cover(sd, pxper))
        hl = radial(lx, ly, -0.010, -0.008, 0.028, 2.0)
        lay.flat("#FFFFFF", hl * cover(sd, pxper) * 0.55)

    # Flour dust: a few faint pale specks on the lower crust.
    rng = np.random.default_rng(7)
    for _ in range(14):
        fx = rng.uniform(-0.70, 0.70)
        fy = rng.uniform(0.18, 0.46)
        fr = rng.uniform(0.012, 0.028)
        speck = cover(sd_ellipse(px, py, fx, fy, fr, fr * 0.8), pxper) * cover(body + 0.03, pxper)
        lay.flat(DOUGH_LIGHT, speck * 0.55)

    edge = (cover(body, pxper) - cover(body + 0.014, pxper)) * np.clip(lam * 1.6 - 0.72, 0, 1)
    lay.flat(DOUGH_LIGHT, edge * 0.75)

    return downsample(lay, out or (w // SS), out or (h // SS))


def draw_oven(w, h, lit=True, out=None):
    px, py, pxper = canvas(w, h)
    lay = blank(w, h)

    body = sd_arch(px, py, 0.0, 0.58, -0.04, 0.72)

    lay.flat(COCOA, cover(body - 0.032, pxper, 0.8))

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

    # Keystone over the mouth.
    key = sd_box(px, py, 0.0, 0.12, 0.075, 0.085, 0.01)
    lay.flat(STONE_LIGHT, cover(key, pxper) * 0.9 * stone_cov)
    lay.flat(STONE_DARK, (cover(key + 0.004, pxper) - cover(key + 0.018, pxper)) * 0.6)

    door = sd_arch(px, py, 0.0, 0.58, 0.20, 0.36)
    lay.flat(STONE_LIGHT, cover(door - 0.048, pxper))
    lay.flat(STONE_DARK, cover(door - 0.020, pxper) * cover(door, pxper) * 0.5)
    lay.flat(COCOA, cover(door - 0.014, pxper, 0.8))

    inner = door - 0.014
    inside = np.clip((0.60 - py), 0.0, 1.0)
    if lit:
        dark = hexc("#180B05") + (hexc("#43200D") - hexc("#180B05")) * inside[..., None]
    else:
        dark = hexc("#211913") + (hexc("#31261D") - hexc("#211913")) * inside[..., None]
    lay.paint(dark, cover(inner, pxper))

    if lit:
        glow = radial(px, py, 0.0, 0.50, 0.60, 1.8)
        lay.flat(HEARTH, glow * cover(inner, pxper) * 0.9)

        # Logs behind the embers.
        for lx, ly, ang in ((-0.10, 0.52, 0.25), (0.08, 0.53, -0.20)):
            ca, sa = math.cos(ang), math.sin(ang)
            rx = (px - lx) * ca + (py - ly) * sa
            ry = -(px - lx) * sa + (py - ly) * ca
            log_sd = np.maximum(sd_box(rx, ry, 0, 0, 0.16, 0.035, 0.03), inner + 0.01)
            lay.flat(WOOD_DEEP, cover(log_sd, pxper) * 0.85)
            lay.flat(WOOD_LIGHT, (cover(log_sd + 0.004, pxper) - cover(log_sd + 0.016, pxper)) * 0.5)

        for cx, cy, r in ((-0.15, 0.47, 0.065), (0.02, 0.49, 0.078),
                          (0.17, 0.46, 0.055)):
            lay.flat(EMBER, radial(px, py, cx, cy, r, 1.2) * cover(inner, pxper))

        for fx, fh, fw in ((-0.05, 0.30, 0.075), (0.10, 0.34, 0.055), (0.02, 0.22, 0.045)):
            tri = sd_triangle(px, py, (fx, 0.50 - fh), (fx - fw, 0.46), (fx + fw, 0.46))
            flame = np.minimum(tri, sd_ellipse(px, py, fx, 0.47, fw, fw * 0.75))
            flame = np.maximum(flame, inner + 0.012)
            halo = blur(cover(flame, pxper), h * 0.012)
            lay.flat(HEARTH, halo * 0.60)
            lay.flat(EMBER, cover(flame, pxper) * 0.95)
            core = np.minimum(tri + fw * 0.45,
                              sd_ellipse(px, py, fx, 0.49, fw * 0.45, fw * 0.45))
            lay.flat("#FFF1C9", cover(core, pxper) * 0.9)
    else:
        # Closed plank door with hinges and a ring handle.
        planks = cover(inner, pxper)
        for k in (-0.24, -0.08, 0.08, 0.24):
            seam = np.clip(1.0 - np.abs(px - k) / 0.006, 0, 1) * planks
            lay.flat(INK, seam * 0.55)
        lay.flat(WOOD, planks * 0.80)
        wood_lam = lambert(px, py, 0.0, 0.30, 0.6, 0.6, 0.7)
        lay.paint(ramp(wood_lam, hexc(WOOD_DEEP), hexc(WOOD), hexc(WOOD_LIGHT), 0.5), planks * 0.6)
        for hy in (0.30, 0.50):
            hinge = sd_box(px, py, -0.22, hy, 0.09, 0.022, 0.01)
            lay.flat(INK, cover(np.maximum(hinge, inner + 0.01), pxper) * 0.9)
        ring = np.abs(np.hypot(px - 0.18, py - 0.40) - 0.055) - 0.012
        lay.flat(INK, cover(ring, pxper) * 0.9)
        lay.flat(STONE_DARK, (cover(ring + 0.003, pxper) - cover(ring + 0.010, pxper)) * 0.4)

    lip = (cover(body + 0.010, pxper) - cover(body + 0.026, pxper)) \
        * np.clip(lam * 1.35 - 0.42, 0, 1)
    lay.paint(np.broadcast_to(hexc(STONE_LIGHT) * 1.04, lay.rgb.shape), lip * 0.65)

    shade = blur(cover(sd_ellipse(px, py, 0.0, 0.62, 0.78, 0.10), pxper), h * 0.016)
    lay.flat(COCOA, shade * 0.20)

    return downsample(lay, out or (w // SS), out or (h // SS))


def draw_sparkle(w, h, out=None):
    px, py, pxper = canvas(w, h)
    lay = blank(w, h)
    r = np.hypot(px, py)
    theta = np.arctan2(py, px)
    shape = 0.055 + 0.945 * np.abs(np.cos(2 * theta)) ** 6.0
    star = (r - 0.66 * shape) * 0.45

    glow = radial(px, py, 0.0, 0.0, 0.90, 2.6)
    lay.flat(GLAZE_LIGHT, glow * 0.55)
    lay.flat("#FFE9C2", radial(px, py, 0.0, 0.0, 0.30, 2.0) * 0.45)
    lay.flat(CREAM, cover(star, pxper))
    lay.flat("#FFFFFF", cover(star - 0.016, pxper) * 0.6)

    for cx, cy, cr in ((-0.56, -0.44, 0.050), (0.60, -0.36, 0.038),
                       (0.48, 0.56, 0.045), (-0.62, 0.48, 0.032)):
        lay.flat(GLAZE_LIGHT, radial(px, py, cx, cy, cr * 2.6, 2.0) * 0.55)
        lay.flat(CREAM, cover(sd_ellipse(px, py, cx, cy, cr, cr), pxper))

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
    lay.flat("#D7B183", stripe * 0.05)

    # Window light shafts from the upper left.
    for sx, sw in ((-0.95, 0.10), (-0.70, 0.07)):
        shaft = np.clip(1.0 - np.abs((u - sx) - (v + 1.0) * 0.55) / sw, 0, 1)
        lay.flat("#FFF8E6", blur(shaft, unit * 0.02) * 0.18 * np.clip(1.0 - yfrac * 1.3, 0, 1))

    glow = radial(u, v, 0.0, yv(0.42), 1.10, 1.5)
    lay.flat("#FFF4DC", glow * 0.34)

    niche = sd_arch(u, v, 0.0, yv(0.755), yv(0.34), 0.30 * w / unit)
    lay.flat("#F2DCB6", cover(niche + 0.10, pxper) * 0.55)
    lay.flat("#FFF7E4", cover(niche, pxper) * 0.60)
    lay.flat("#DDBF93", (cover(niche + 0.012, pxper) - cover(niche + 0.040, pxper)) * 0.45)

    counter = sd_box(u, v, 0.0, yv(0.89), 1.4 * w / unit, 0.11 * h / unit)
    wood_lam = lambert(u, v, 0.0, yv(0.74), 2.0, 0.4, 0.9)
    wood = ramp(wood_lam, hexc("#8A5227"), hexc("#B4713A"), hexc("#CE8C4E"), 0.55)
    lay.paint(wood, cover(counter, pxper))
    lip_y = yv(0.783)
    lay.flat("#E0A468", cover(sd_box(u, v, 0.0, lip_y, 1.4 * w / unit, 0.014 * h / unit, 0.004),
                               pxper) * 0.85)
    grain = 0.5 + 0.5 * np.sin(v * 78.0 + np.sin(u * 5.0) * 1.6)
    lay.flat("#7A4622", grain * cover(counter, pxper) * 0.07)
    lay.flat("#6B3B1B", cover(sd_box(u, v, 0.0, yv(0.972), 1.4 * w / unit, 0.012, 0.004),
                               pxper) * 0.4)

    shelf_y = yv(0.315)
    shelf_x = 0.72 * w / unit
    half = 0.20 * w / unit
    for sx in (-shelf_x, shelf_x):
        bar = sd_box(u, v, sx, shelf_y, half, 0.018, 0.009)
        lay.flat(COCOA, blur(cover(sd_box(u, v, sx, shelf_y + 0.030, half * 0.95, 0.012),
                                   pxper), unit * 0.006) * 0.16)
        lay.flat("#8B5A2B", cover(bar, pxper) * 0.85)
        lay.flat("#C58F55", cover(sd_box(u, v, sx, shelf_y - 0.012, half * 0.98, 0.005, 0.002),
                                   pxper) * 0.6)
        for bx in (-0.105, 0.0, 0.105):
            loaf = sd_ellipse(u, v, sx + bx, shelf_y - 0.068, 0.072, 0.050)
            lay.flat(COCOA, blur(cover(loaf, pxper), unit * 0.006) * 0.13)
            lay.flat(DOUGH_DARK, cover(loaf, pxper) * 0.42)
            lay.flat(DOUGH_LIGHT, cover(loaf - 0.012, pxper) * 0.26)
            for k in (-0.030, 0.030):
                lay.flat("#8C5A2C", cover(sd_ellipse(u, v, sx + bx + k, shelf_y - 0.080, 0.016, 0.007),
                                           pxper) * 0.5)

    # Dust motes in the light.
    rng = np.random.default_rng(20261205)
    for _ in range(40):
        mx = rng.uniform(-1.0, 0.3) * w / unit
        my = rng.uniform(-1.0, 0.2) * h / unit
        mr = rng.uniform(0.004, 0.010)
        lay.flat("#FFFFFF", radial(u, v, mx, my, mr * 2.0, 1.6) * 0.35)

    vig = 1.0 - (np.hypot(px * 0.88, py * 0.82) ** 2.4) * 0.30
    lay.rgb = np.clip(lay.rgb * np.clip(vig, 0.6, 1.0)[..., None], 0.0, 1.0)

    grain = rng.normal(0.0, 1.0, (h, w)).astype(np.float32)
    lay.rgb = np.clip(lay.rgb + grain[..., None] * 0.005, 0.0, 1.0)

    return downsample(lay, w // BG_SS, h // BG_SS).convert("RGB")


# ---------------------------------------------------------------------------
# UI chrome (nine-slice)
#
# Every chrome sprite is drawn in a normalised box where the nine-slice inset
# band is wide enough to hold the full corner radius, border, bevel and sheen.
# The centre cell is a flat fill so the runtime can stretch it to any size.
# ---------------------------------------------------------------------------

def chrome_canvas(w, h):
    # Pixel-space coordinates (0..w, 0..h) at supersample resolution.
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    return x + 0.5, y + 0.5


def sd_rbox_px(x, y, x0, y0, x1, y1, r):
    cx, cy = (x0 + x1) * 0.5, (y0 + y1) * 0.5
    return sd_box(x, y, cx, cy, (x1 - x0) * 0.5, (y1 - y0) * 0.5, r)


def sd_rbox_top_px(x, y, x0, y0, x1, y1, r):
    """Rounded on the top corners only, square at the bottom (tabs)."""
    full = sd_rbox_px(x, y, x0, y0, x1, y1 + r * 2.0, r)
    return np.maximum(full, y - y1)


def cov_px(sd, soft=1.0):
    return np.clip(0.5 - sd / soft, 0.0, 1.0)


def vgrad(y, y0, y1):
    return np.clip((y - y0) / max(y1 - y0, 1e-6), 0.0, 1.0)


def draw_frame(w, h, *, radius, border, face_top, face_bottom, border_color,
               bevel_light, bevel_dark, bevel=3.0, shadow=0.0, sheen=0.0,
               recessed=False, top_only=False, inner_line=None):
    """Generic framed box at output size w x h (drawn at SS)."""
    W, H = w * SS, h * SS
    x, y = chrome_canvas(W, H)
    lay = blank(W, H)
    R = radius * SS
    B = border * SS
    BV = bevel * SS
    inset = 1.0 * SS

    shape = (sd_rbox_top_px if top_only else sd_rbox_px)

    if shadow > 0.0:
        sh = shape(x, y, inset, inset + shadow * SS, W - inset, H - inset + shadow * SS * 0.5, R)
        lay.flat(COCOA, blur(cov_px(sh), shadow * SS * 0.8) * 0.30)

    outer = shape(x, y, inset, inset, W - inset, H - inset, R)
    lay.flat(border_color, cov_px(outer))

    face = shape(x, y, inset + B, inset + B, W - inset - B, H - inset - B, max(R - B, 1.0))
    t = vgrad(y, inset + B, H - inset - B)
    face_rgb = hexc(face_top)[None, None, :] * (1.0 - t[..., None]) + hexc(face_bottom)[None, None, :] * t[..., None]
    lay.paint(np.broadcast_to(face_rgb, lay.rgb.shape), cov_px(face))

    # Bevel: light along top/left, dark along bottom/right (swapped when recessed).
    band = cov_px(face) - cov_px(face + BV)
    top_left = np.clip(1.0 - vgrad(y, inset + B, inset + B + BV * 1.6), 0, 1)
    left = np.clip(1.0 - np.clip((x - inset - B) / (BV * 1.6), 0, 1), 0, 1)
    bottom = vgrad(y, H - inset - B - BV * 1.6, H - inset - B)
    right = np.clip((x - (W - inset - B - BV * 1.6)) / (BV * 1.6), 0, 1)
    lit = np.maximum(top_left, left) * band
    dim = np.maximum(bottom, right) * band
    if recessed:
        lit, dim = dim, lit
    lay.flat(bevel_light, lit * 0.85)
    lay.flat(bevel_dark, dim * 0.70)

    if inner_line:
        colour, offset = inner_line
        line_sd = shape(x, y, inset + B + offset * SS, inset + B + offset * SS,
                        W - inset - B - offset * SS, H - inset - B - offset * SS,
                        max(R - B - offset * SS, 1.0))
        lay.flat(colour, (cov_px(line_sd + 1.0 * SS) - cov_px(line_sd + 2.2 * SS)) * 0.55)

    if sheen > 0.0:
        # Glossy highlight across the upper face, contained within the top inset.
        sheen_sd = shape(x, y, inset + B + 2 * SS, inset + B + 2 * SS,
                         W - inset - B - 2 * SS, inset + B + sheen * SS, max(R - B - 2 * SS, 1.0))
        fade = 1.0 - vgrad(y, inset + B + 2 * SS, inset + B + sheen * SS)
        lay.flat("#FFFFFF", cov_px(sheen_sd) * fade * 0.28)

    return downsample(lay, w, h)


def draw_panel(w=96, h=96):
    return draw_frame(w, h, radius=14, border=3, face_top=CREAM, face_bottom=CREAM_DEEP,
                      border_color=COCOA, bevel_light="#FFFFFF", bevel_dark=STONE_DARK,
                      bevel=3.0, shadow=4.0, inner_line=(DOUGH_DARK, 4))


def draw_panel_hud(w=96, h=72):
    return draw_frame(w, h, radius=12, border=3, face_top=WOOD_LIGHT, face_bottom=WOOD,
                      border_color=COCOA, bevel_light="#C98A4F", bevel_dark=WOOD_DEEP,
                      bevel=3.0, shadow=3.0, inner_line=(DOUGH, 3))


def draw_button(w=96, h=72, pressed=False):
    if pressed:
        return draw_frame(w, h, radius=14, border=3, face_top=GLAZE_DARK, face_bottom=GLAZE,
                          border_color=COCOA, bevel_light=GLAZE_LIGHT, bevel_dark=GLAZE_DARK,
                          bevel=3.0, shadow=0.0, recessed=True)
    return draw_frame(w, h, radius=14, border=3, face_top=GLAZE_LIGHT, face_bottom=GLAZE,
                      border_color=COCOA, bevel_light="#FFE2B5", bevel_dark=GLAZE_DARK,
                      bevel=3.0, shadow=4.0, sheen=12.0)


def draw_tab(w=96, h=64, active=True):
    if active:
        return draw_frame(w, h, radius=12, border=3, face_top=CREAM, face_bottom=CREAM_DEEP,
                          border_color=COCOA, bevel_light="#FFFFFF", bevel_dark=STONE_DARK,
                          bevel=3.0, shadow=0.0, top_only=True, sheen=10.0)
    return draw_frame(w, h, radius=12, border=3, face_top=STONE, face_bottom=STONE_DARK,
                      border_color=COCOA_SOFT, bevel_light=STONE_LIGHT, bevel_dark=COCOA_SOFT,
                      bevel=2.0, shadow=0.0, top_only=True, recessed=True)


def draw_tray(w=96, h=96):
    return draw_frame(w, h, radius=12, border=2, face_top="#D9C09A", face_bottom="#C9AC82",
                      border_color=COCOA_SOFT, bevel_light=STONE_LIGHT, bevel_dark=COCOA_SOFT,
                      bevel=4.0, shadow=0.0, recessed=True)


def draw_progress(w=64, h=32, fill=False):
    if fill:
        return draw_frame(w, h, radius=14, border=2, face_top=EMBER, face_bottom=HEARTH,
                          border_color=GLAZE_DARK, bevel_light="#FFF1C9", bevel_dark=GLAZE_DARK,
                          bevel=2.0, shadow=0.0, sheen=6.0)
    return draw_frame(w, h, radius=14, border=2, face_top="#C2A47C", face_bottom="#D8BE98",
                      border_color=COCOA, bevel_light=STONE_LIGHT, bevel_dark=COCOA_SOFT,
                      bevel=2.0, shadow=0.0, recessed=True)


# Nine-slice insets. Each is wide enough to hold the corner radius + border +
# bevel + sheen so the centre cell is a flat fill.
CHROME = {
    "panel.png":          {"size": [96, 96], "inset": 28, "use": "card and plinth frame"},
    "panel_hud.png":      {"size": [96, 72], "inset": 24, "use": "dark wood HUD bar"},
    "button.png":         {"size": [96, 72], "inset": 26, "use": "idle action button"},
    "button_press.png":   {"size": [96, 72], "inset": 26, "use": "held action button, recessed bevel"},
    "tab_active.png":     {"size": [96, 64], "inset": 24, "use": "selected tab, square bottom"},
    "tab_idle.png":       {"size": [96, 64], "inset": 24, "use": "unselected tab, recessed"},
    "tray.png":           {"size": [96, 96], "inset": 30, "use": "recessed shelf tray behind the bun grid"},
    "progress_track.png": {"size": [64, 32], "inset": 15, "use": "sunken progress capsule"},
    "progress_fill.png":  {"size": [64, 32], "inset": 15, "use": "hearth-lit fill capsule"},
}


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

    chrome = {
        "panel.png": draw_panel(),
        "panel_hud.png": draw_panel_hud(),
        "button.png": draw_button(pressed=False),
        "button_press.png": draw_button(pressed=True),
        "tab_active.png": draw_tab(active=True),
        "tab_idle.png": draw_tab(active=False),
        "tray.png": draw_tray(),
        "progress_track.png": draw_progress(fill=False),
        "progress_fill.png": draw_progress(fill=True),
    }
    for name, img in chrome.items():
        assert list(img.size) == CHROME[name]["size"], name
        save(img, name)

    # Contact sheet: painted art on the background plus a chrome strip.
    sheet = wide.resize((1200, 675), Image.LANCZOS).convert("RGBA")
    for img, cx, cy, s in ((oven_on, 0.235, 0.60, 0.44), (bun, 0.5, 0.46, 0.50),
                           (spark, 0.70, 0.31, 0.16)):
        sprite = img.resize((int(1200 * s), int(1200 * s)), Image.LANCZOS)
        sheet.alpha_composite(sprite, (int(1200 * cx - sprite.width / 2),
                                       int(675 * cy - sprite.height / 2)))
    sheet.alpha_composite(icon.resize((128, 128), Image.LANCZOS), (1200 - 176, 40))
    strip_x = 24
    for name in ("panel.png", "panel_hud.png", "button.png", "button_press.png",
                 "tab_active.png", "tab_idle.png", "tray.png", "progress_track.png",
                 "progress_fill.png"):
        img = chrome[name]
        sheet.alpha_composite(img, (strip_x, 675 - img.height - 24))
        strip_x += img.width + 12
    sheet.convert("RGB").save(os.path.join(OUT, "preview.png"))
    print("wrote assets/sprites/bakery/preview.png")

    sprites = {
        "bun.png": {"size": [512, 512], "use": "click target; press scale 0.94 over 90 ms"},
        "bun_icon.png": {"size": [64, 64], "use": "bun counter glyph"},
        "oven.png": {"size": [512, 512], "use": "owned oven, level >= 1"},
        "oven_unlit.png": {"size": [512, 512], "use": "first upgrade offer, level == 0"},
        "sparkle.png": {"size": [256, 256], "use": "one-shot hit burst, 220 ms, additive"},
        "background_wide.png": {"size": [1600, 900], "use": "16:9 shell and desktop"},
        "background_tall.png": {"size": [900, 1600], "use": "9:16 phone, counter anchors the bottom"},
    }
    for name, meta in CHROME.items():
        i = meta["inset"]
        sprites[name] = {
            "size": meta["size"],
            "use": meta["use"],
            "nineSlice": {"left": i, "top": i, "right": i, "bottom": i},
        }

    manifest = {
        "asset": {
            "name": "Poko Bakery",
            "style": "storybook patisserie, gouache shading, golden-hour hearth light",
            "version": "3.0",
            "generator": "assets/sprites/scripts/build_bakery_sprites.py",
            "rule": "assets/rules/bakery_click.mute",
            "screens": ["assets/ui/bakery/shop.ui.json", "assets/ui/bakery/oven.ui.json"],
        },
        "palette": {
            "cocoa": COCOA, "cocoa_soft": COCOA_SOFT,
            "dough_dark": DOUGH_DARK, "dough": DOUGH, "dough_light": DOUGH_LIGHT,
            "glaze_dark": GLAZE_DARK, "glaze": GLAZE, "glaze_light": GLAZE_LIGHT,
            "cream": CREAM, "cream_deep": CREAM_DEEP,
            "stone": STONE, "stone_light": STONE_LIGHT, "stone_dark": STONE_DARK,
            "wood": WOOD, "wood_light": WOOD_LIGHT, "wood_deep": WOOD_DEEP,
            "hearth": HEARTH, "ember": EMBER, "ink": INK,
        },
        "sprites": sprites,
        "anchor": {
            "bun": "centre, contact shadow baked in at y +0.60",
            "oven": "base at y +0.63 on the canvas",
            "background": "counter lip at 78% height, niche centre clear for the bun",
        },
        "notes": {
            "lighting": "warm key from the upper left, cool shadow, hearth bounce in the oven",
            "outline": "tinted cocoa at 35-45% alpha, never pure black",
            "bun": "creased crown, sesame, flour dust, glaze pooling in the crease",
            "oven": "brick courses with recessed mortar and keystone; lit mouth has logs, embers and three flame layers",
            "oven_unlit": "closed plank door with iron hinges and ring handle",
            "background": "re-laid-out per aspect ratio, not cropped; window shafts and dust motes carry depth",
            "chrome": "all detail sits inside the nine-slice inset band; the centre cell is a flat fill and may be stretched freely",
            "states": "button_press and tab_idle are the recessed variants; swap the nineSlice image on press / inactive",
        },
    }
    with open(os.path.join(OUT, "manifest.json"), "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")
    print("wrote assets/sprites/bakery/manifest.json")


if __name__ == "__main__":
    build()
