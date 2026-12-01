#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Regenerate the original NACHTKERN reference models and scene."""
import binascii
import hashlib
import json
import math
import struct
import zlib
from pathlib import Path

root = Path(__file__).resolve().parent
models = root / "models"
models.mkdir(exist_ok=True)


def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", binascii.crc32(kind + data))


def texture(colors):
    size = 16
    pixels = b"".join(
        b"\x00" + b"".join(bytes(colors[(x // 4 + y // 4) % 2]) for x in range(size))
        for y in range(size)
    )
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(pixels, 9)) + chunk(b"IEND", b""))


def geometry():
    faces = [
        ((1, 0, 0), (0, 0, -1), (0, 1, 0)),
        ((-1, 0, 0), (0, 0, 1), (0, 1, 0)),
        ((0, 1, 0), (1, 0, 0), (0, 0, -1)),
        ((0, -1, 0), (1, 0, 0), (0, 0, 1)),
        ((0, 0, 1), (1, 0, 0), (0, 1, 0)),
        ((0, 0, -1), (-1, 0, 0), (0, 1, 0)),
    ]
    positions, normals, coords, indices = [], [], [], []
    for face, (normal, u, v) in enumerate(faces):
        for x, y in ((0, 0), (1, 0), (1, 1), (0, 1)):
            positions.extend(n / 2 + (x - 0.5) * a + (y - 0.5) * b for n, a, b in zip(normal, u, v))
            normals.extend(normal)
            coords.extend((x, y))
        indices.extend(face * 4 + n for n in (0, 1, 2, 0, 2, 3))
    return [
        struct.pack("<" + "f" * len(values), *values) for values in (positions, normals, coords)
    ] + [struct.pack("<" + "H" * len(indices), *indices)]


def model_document(embedded, image):
    geom = geometry()
    binary = b"".join(geom)
    views = []
    offset = 0
    for i, data in enumerate(geom):
        views.append({"buffer": 0, "byteOffset": offset, "byteLength": len(data), "target": 34963 if i == 3 else 34962})
        offset += len(data)
    image_source = {"uri": "checker.png"}
    buffer = {"byteLength": len(binary), "uri": "block.bin"}
    if embedded:
        views.append({"buffer": 0, "byteOffset": offset, "byteLength": len(image)})
        binary += image
        image_source = {"bufferView": 4, "mimeType": "image/png"}
        buffer = {"byteLength": len(binary)}
    doc = {
        "asset": {"version": "2.0", "generator": "NACHTKERN reference generator"},
        "scene": 0, "scenes": [{"nodes": [0]}],
        "nodes": [{"name": "Textured cube", "mesh": 0}], "buffers": [buffer], "bufferViews": views,
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "count": 24, "type": "VEC3",
             "min": [-0.5, -0.5, -0.5], "max": [0.5, 0.5, 0.5]},
            {"bufferView": 1, "componentType": 5126, "count": 24, "type": "VEC3"},
            {"bufferView": 2, "componentType": 5126, "count": 24, "type": "VEC2"},
            {"bufferView": 3, "componentType": 5123, "count": 36, "type": "SCALAR"},
        ],
        "images": [image_source], "textures": [{"source": 0}],
        "materials": [{"name": "Painted metal" if embedded else "Ceramic composite",
                       "pbrMetallicRoughness": {"baseColorTexture": {"index": 0},
                                                "metallicFactor": 0.22 if embedded else 0.04,
                                                "roughnessFactor": 0.42 if embedded else 0.83}}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2},
                                    "indices": 3, "material": 0}]}],
    }
    return doc, binary


def write_json(path, data):
    path.write_text(json.dumps(data, indent=2, sort_keys=True) + "\n", encoding="utf-8")


checker = texture(((130, 146, 165), (190, 201, 209)))
doc, binary = model_document(False, checker)
write_json(models / "block.gltf", doc)
(models / "block.bin").write_bytes(binary)
(models / "checker.png").write_bytes(checker)

paint = texture(((163, 63, 24), (234, 133, 57)))
doc, binary = model_document(True, paint)
doc["nodes"][0]["translation"] = [0, 0, 0.08]
json_chunk = json.dumps(doc, separators=(",", ":"), sort_keys=True).encode()
json_chunk += b" " * (-len(json_chunk) % 4)
binary += b"\0" * (-len(binary) % 4)
payload = struct.pack("<I4s", len(json_chunk), b"JSON") + json_chunk + struct.pack("<I4s", len(binary), b"BIN\0") + binary
(models / "paint.glb").write_bytes(struct.pack("<4sII", b"glTF", 2, len(payload) + 12) + payload)


def uuid(index):
    return f"60000000-0000-4000-8000-{index:012d}"


def entity(index, name, pos, scale=(1, 1, 1), rot=(0, 0, 0, 1), **components):
    return {"id": uuid(index), "name": name,
            "transform": {"position": pos, "rotation": rot, "scale": scale}, **components}


def object_(index, name, pos, scale, material="block.gltf", **components):
    return entity(index, name, pos, scale, asset="models/" + material, **components)


def viewpoint(index, name, pos, target, projection):
    x, y, z = (b - a for a, b in zip(pos, target))
    yaw = math.atan2(-x, -z) / 2
    pitch = math.atan2(y, math.hypot(x, z)) / 2
    rotation = (math.cos(yaw) * math.sin(pitch), math.sin(yaw) * math.cos(pitch),
                -math.sin(yaw) * math.sin(pitch), math.cos(yaw) * math.cos(pitch))
    return entity(index, name, pos, rot=rotation, camera={"projection": projection, "fov_degrees": 63,
                  "ortho_height": 12, "near": 0.05, "far": 60})


entities = [
    entity(1, "Room root", (0, 0, -0.5)),
    object_(2, "Floor", (0, -0.15, 0), (9, 0.3, 10), parent=uuid(1)),
    object_(3, "Back wall", (0, 1.65, -5), (9, 3.3, 0.22), parent=uuid(1)),
    object_(4, "Left wall", (-4.5, 1.2, 0), (0.22, 2.4, 10), parent=uuid(1)),
    object_(5, "Right low wall", (4.5, 0.9, -1), (0.22, 1.8, 8), parent=uuid(1)),
    object_(6, "Plinth", (0, 0.29, -1.6), (2.6, 0.58, 2.4), parent=uuid(1)),
    object_(7, "Instrument housing", (0, 1.29, -1.6), (1.4, 1.42, 1.1), "paint.glb", parent=uuid(1)),
    object_(8, "Rear crate", (-2.9, 0.55, -3.1), (1.0, 1.1, 1.0), "paint.glb", parent=uuid(1)),
    object_(9, "Right crate", (2.95, 0.39, 0.75), (1.1, 0.78, 1.1), "paint.glb", parent=uuid(1)),
    object_(10, "Back sill", (0, 0.19, -4.7), (8.5, 0.38, 0.46), "paint.glb", parent=uuid(1)),
    viewpoint(11, "Entry", (0, 1.85, 5.4), (0, 1.08, -2.5), "perspective"),
    viewpoint(12, "Overview", (7.5, 6.8, 8.5), (0, 0.6, -1.0), "orthographic"),
    viewpoint(13, "Detail", (-2.5, 1.55, 1.7), (0, 1.1, -2.0), "perspective"),
]
write_json(root / "scene.json", {"schema_version": 1, "entities": sorted(entities, key=lambda e: e["id"])})
(root / "SHA256SUMS").write_text("".join(
    f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.relative_to(root).as_posix()}\n"
    for path in [root / "scene.json", *sorted(models.iterdir())]
), encoding="utf-8")
