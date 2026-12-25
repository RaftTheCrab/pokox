"""Measure the six-view reference silhouettes.

Run: blender -b --factory-startup -P scripts/measure_reference.py

Prints, per view, the grey silhouette bounding box and the horizontal run
pattern (start,end spans of solid body) sampled down the view, so the block
proportions can be read off the reference instead of guessed.
"""
import sys
import numpy as np
import bpy

REF = "C:/Users/mysti.LAPTOP.000/Desktop/Project Poko/.mlai/attachments/64bc9bdb-reference.webp"

img = bpy.data.images.load(REF)
W, H = img.size
px = np.array(img.pixels[:], dtype=np.float32).reshape(H, W, img.channels)
px = px[::-1]  # bpy stores bottom-up
lum = px[:, :, :3].mean(axis=2)

# body grey is clearly darker than the white page, black labels are far darker
body = (lum > 0.30) & (lum < 0.94)

cells = {
    "FRONT": (0, 341, 0, 500),
    "BACK": (341, 683, 0, 500),
    "RIGHT": (683, 1024, 0, 500),
    "LEFT": (0, 341, 512, 1012),
    "TOP": (341, 683, 512, 1012),
    "BOTTOM": (683, 1024, 512, 1012),
}


def runs(mask_row):
    idx = np.flatnonzero(mask_row)
    if idx.size == 0:
        return []
    split = np.flatnonzero(np.diff(idx) > 1)
    out = []
    start = idx[0]
    for s in split:
        out.append((int(start), int(idx[s])))
        start = idx[s + 1]
    out.append((int(start), int(idx[-1])))
    return [r for r in out if r[1] - r[0] >= 2]


for name, (x0, x1, y0, y1) in cells.items():
    sub = body[y0:y1, x0:x1]
    ys = np.flatnonzero(sub.any(axis=1))
    xs = np.flatnonzero(sub.any(axis=0))
    if ys.size == 0:
        print(f"{name}: EMPTY")
        continue
    top, bot, left, right = int(ys[0]), int(ys[-1]), int(xs[0]), int(xs[-1])
    print(f"\n== {name} cell={x0},{y0} bbox w={right-left+1} h={bot-top+1} "
          f"x[{left},{right}] y[{top},{bot}]")
    prev = None
    for yy in range(top, bot + 1, 3):
        rr = runs(sub[yy])
        if not rr:
            continue
        key = tuple((a - left, b - left) for a, b in rr)
        if key != prev:
            print(f"   y={yy-top:4d} rel  spans={key}")
            prev = key
