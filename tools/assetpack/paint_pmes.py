"""Bake per-vertex colour into the arena PMES files from the exported GLBs.

Run: python tools/assetpack/paint_pmes.py

The arena GLBs in assets/scenes/export/ carry positions and normals only. This
script welds their vertices on (position, normal), paints each vertex from its
position with a material palette, and writes PMES v1 with a 36-byte stride:
float3 position @0, float3 normal @12 and a display-referred float3 RGB colour
@24. The engine reads that colour when the stride is at least 36; geometry-only
files keep a 24-byte stride.
"""
import json
import math
import os
import struct

HERE = os.path.dirname(os.path.abspath(__file__))
EXPORT = os.path.join(HERE, "..", "..", "assets", "scenes", "export")
ASSETS = os.path.join(HERE, "..", "..", "assets")
TAU = math.pi * 2.0


def read_glb(path):
    data = open(path, "rb").read()
    magic, version, _length = struct.unpack("<4sII", data[:12])
    if magic != b"glTF" or version != 2:
        raise SystemExit("%s: not a glTF 2 binary" % path)
    offset = 12
    doc = None
    binary = None
    while offset < len(data):
        chunk_length, chunk_type = struct.unpack("<II", data[offset:offset + 8])
        body = offset + 8
        if chunk_type == 0x4E4F534A:
            doc = json.loads(data[body:body + chunk_length])
        else:
            binary = body
        offset = body + chunk_length
    primitive = doc["meshes"][0]["primitives"][0]
    accessors = doc["accessors"]
    views = doc["bufferViews"]

    def read(index, components):
        accessor = accessors[index]
        if accessor["componentType"] != 5126:
            raise SystemExit("attribute %d is not float" % index)
        view = views[accessor["bufferView"]]
        start = binary + view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
        values = struct.unpack_from("<%df" % (accessor["count"] * components), data, start)
        return [values[i:i + components] for i in range(0, len(values), components)]

    positions = read(primitive["attributes"]["POSITION"], 3)
    normals = read(primitive["attributes"]["NORMAL"], 3)
    accessor = accessors[primitive["indices"]]
    view = views[accessor["bufferView"]]
    start = binary + view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
    fmt = {5123: "H", 5125: "I"}[accessor["componentType"]]
    indices = list(struct.unpack_from("<%d%s" % (accessor["count"], fmt), data, start))
    return positions, normals, indices


def engine_to_blender(x, y, z):
    return (x, -z, y)


def paint_floor(x, y, z):
    r = math.hypot(x, y)
    if z < -0.03:
        return (0.115, 0.125, 0.145)
    if r > 8.45:
        return (0.42, 0.42, 0.40) if z > 0.30 else (0.30, 0.31, 0.33)
    if r > 7.45:
        return (0.34, 0.345, 0.355)
    if r < 0.30:
        return (0.30, 0.24, 0.14)
    if r < 1.75:
        return (0.58, 0.45, 0.22) if z > 0.07 else (0.20, 0.215, 0.24)
    if 3.28 < r < 3.46 or 5.08 < r < 5.26:
        return (0.58, 0.45, 0.22)
    sector = int(((math.atan2(y, x) + TAU) % TAU) / (TAU / 12.0))
    tone = 0.225 + 0.012 * (sector % 2)
    return (tone, tone * 1.06, tone * 1.18)


def paint_pillar(x, y, z):
    flute = 0.5 + 0.5 * math.cos(12.0 * math.atan2(y, x))
    if z < -0.86:
        return (0.125, 0.13, 0.145)
    if z < -0.735:
        return (0.36, 0.345, 0.32)
    if z < -0.635:
        return (0.58, 0.45, 0.22)
    if z < 0.515:
        base = 0.50 + 0.10 * flute
        return (base, base * 0.965, base * 0.90)
    if z < 0.64:
        return (0.58, 0.45, 0.22)
    if z < 0.75:
        return (0.40, 0.385, 0.35)
    return (0.78, 0.62, 0.28)


def paint_pad(x, y, z):
    r = math.hypot(x, y)
    if r > 1.12:
        return (0.20, 0.42, 0.40)
    if z < 0.02:
        return (0.13, 0.135, 0.15)
    if r > 0.90:
        return (0.52, 0.54, 0.54)
    if r > 0.76:
        return (0.16, 0.20, 0.22)
    if r > 0.55:
        return (0.10, 0.42, 0.40)
    if r > 0.34:
        return (0.14, 0.62, 0.56)
    return (0.62, 0.95, 0.88)


PAINTERS = {"arena_floor": paint_floor, "pillar": paint_pillar, "goal_pad": paint_pad}


def bake(name):
    positions, normals, indices = read_glb(os.path.join(EXPORT, name + ".glb"))
    paint = PAINTERS[name]
    welded = {}
    out_positions = []
    out_normals = []
    colors = []
    out_indices = []
    for source in indices:
        key = (tuple(round(v, 5) for v in positions[source]),
               tuple(round(v, 4) for v in normals[source]))
        target = welded.get(key)
        if target is None:
            target = len(out_positions)
            welded[key] = target
            x, y, z = positions[source]
            out_positions.append((x, y, z))
            out_normals.append(normals[source])
            colors.append(paint(*engine_to_blender(x, y, z)))
        out_indices.append(target)

    blob = bytearray(b"PMES")
    blob += struct.pack("<IIII", 1, len(out_positions), len(out_indices), 36)
    for position, normal, color in zip(out_positions, out_normals, colors):
        blob += struct.pack("<9f", *position, *normal, *color)
    blob += struct.pack("<%dI" % len(out_indices), *out_indices)
    path = os.path.join(ASSETS, name + ".pmes")
    with open(path, "wb") as handle:
        handle.write(blob)
    print("wrote %s: %d verts, %d indices, %d bytes"
          % (os.path.basename(path), len(out_positions), len(out_indices), len(blob)))


if __name__ == "__main__":
    for mesh_name in ("arena_floor", "pillar", "goal_pad"):
        bake(mesh_name)
