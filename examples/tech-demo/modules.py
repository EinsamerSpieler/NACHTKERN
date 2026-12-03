# SPDX-License-Identifier: MPL-2.0
"""Original industrial glTF geometry and tileable material textures."""
import json
import math
import random
import shutil
import struct
import zlib
from pathlib import Path


PALETTES = {
    "concrete": ((115, 113, 104), 0, 211),
    "steel": ((109, 123, 130), 218, 112),
    "rust": ((119, 62, 33), 55, 221),
    "paint": ((163, 109, 40), 45, 154),
    "green": ((49, 86, 79), 72, 163),
    "rubber": ((42, 43, 41), 0, 229),
    "lamp": ((218, 219, 198), 0, 102),
    "exit": ((84, 189, 121), 0, 112),
    "alarm": ((223, 59, 39), 0, 119),
}

# PBR maps are CC0 assets from Poly Haven, retained at their authored 2K size.
# UVs are expressed in metres; each set's recorded physical width controls tiling.
PBR_ASSETS = {
    "concrete": ("concrete", 4.0),
    "floor": ("floor", 2.0),
    "steel": ("steel", 2.0),
    "rust": ("rust", 1.0),
}
PBR_HIGH_RES_MODELS = frozenset({
    "concrete-0.28-4.8-12.600000000000001",
    "concrete-0.28-4.8-13.8",
    "floor-4.4-0.34-4",
    "floor-6-0.34-6",
})


def png(path, size, pixels):
    def chunk(name, data):
        return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))
    rows = b"".join(b"\0" + pixels[i:i + size * 3] for i in range(0, len(pixels), size * 3))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 2, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


def textures(root):
    size = 128
    for index, (name, (color, metal, rough)) in enumerate(PALETTES.items()):
        if name in PBR_ASSETS:
            continue
        rng = random.Random(1019 + index)
        heights = []
        for y in range(size):
            for x in range(size):
                u, v = x * math.tau / size, y * math.tau / size
                stain = (math.sin(u + math.sin(2*v)) + 0.6 * math.cos(2*v - u)
                         + 0.25 * math.sin(7*v + 5*u)) / 1.85
                pits = rng.uniform(-0.15, 0.15)
                ribs = 0.1 * math.sin(16*u) if name == "steel" else 0
                heights.append(stain * 0.2 + pits + ribs)
        maps = [bytearray(), bytearray(), bytearray()]
        for y in range(size):
            for x in range(size):
                def height(a, b):
                    return heights[(b % size) * size + (a % size)]
                h = height(x, y)
                normal = (0.37*(height(x-1,y)-height(x+1,y)),
                          0.37*(height(x,y-1)-height(x,y+1)), 1)
                length = math.sqrt(sum(n*n for n in normal))
                maps[0].extend(max(0, min(255, round(c * (1 + h * 0.45)))) for c in color)
                maps[1].extend(round(127.5 + n/length*127.5) for n in normal)
                maps[2].extend((round(235 + h * 35), max(0, min(255, round(rough - h * 62))), metal))
        for suffix, data in zip(("color", "normal", "orm"), maps):
            png(root / f"{name}-{suffix}.png", size, bytes(data))
    source = Path(__file__).resolve().parent / "assets" / "pbr"
    for stem, _ in PBR_ASSETS.values():
        for channel in ("base", "normal", "arm"):
            for suffix in ("", "_1k"):
                filename = f"{stem}_{channel}{suffix}.jpg"
                shutil.copyfile(source / filename, root / filename)


class Module:
    def __init__(self):
        self.vertices = {}

    def triangle(self, material, positions, normals, uv):
        self.vertices.setdefault(material, []).extend(zip(positions, normals, uv))

    def quad(self, material, points, normal, width, height):
        tile_width = PBR_ASSETS.get(material, (None, 1.0))[1]
        width, height = width / tile_width, height / tile_width
        uv = [(0, 0), (width, 0), (width, height), (0, height)]
        for indices in ((0, 1, 2), (0, 2, 3)):
            self.triangle(material, [points[i] for i in indices], [normal]*3, [uv[i] for i in indices])

    def box(self, material, center, size):
        for axis in range(3):
            u, v = (axis+1)%3, (axis+2)%3
            for sign in (-1, 1):
                points = []
                normal = tuple(sign if i == axis else 0 for i in range(3))
                for a, b in ((-1,-1),(1,-1),(1,1),(-1,1)):
                    point = list(center)
                    point[axis] += sign * size[axis]/2
                    point[u] += a * size[u]/2
                    point[v] += b * sign * size[v]/2
                    points.append(point)
                self.quad(material, points, normal, size[u], size[v])
        return self

    def pipe(self, material, center, radius, length, axis=2, sides=24):
        u, v = (axis+1)%3, (axis+2)%3
        tile_width = PBR_ASSETS.get(material, (None, 1.0))[1]
        def point(offset, angle):
            p, n = list(center), [0., 0., 0.]
            n[u], n[v] = math.cos(angle), math.sin(angle)
            p[axis] += offset
            p[u] += n[u]*radius
            p[v] += n[v]*radius
            return p, n
        for i in range(sides):
            a, b = math.tau*i/sides, math.tau*(i+1)/sides
            points, normals = zip(point(-length/2,a), point(-length/2,b), point(length/2,b), point(length/2,a))
            uv = [(a*radius/tile_width,0),(b*radius/tile_width,0),
                  (b*radius/tile_width,length/tile_width),(a*radius/tile_width,length/tile_width)]
            for indices in ((0,1,2),(0,2,3)):
                self.triangle(material, [points[j] for j in indices], [normals[j] for j in indices], [uv[j] for j in indices])
            for side, edge in ((-1,(1,0)),(1,(3,2))):
                cap = list(center)
                cap[axis] += side * length/2
                n = tuple(side if k == axis else 0 for k in range(3))
                tile = 1 / tile_width
                self.triangle(material, [cap, *(points[j] for j in edge)], [n]*3,
                              [(0,0),(tile,0),(tile,tile)])
        return self

    def write(self, root, name):
        data = bytearray()
        model = dict(asset={"version": "2.0"}, scene=0, scenes=[{"nodes":[0]}],
                     nodes=[{"mesh":0}], meshes=[{"primitives":[]}], bufferViews=[],
                     accessors=[], materials=[], images=[], textures=[],
                     samplers=[{"magFilter":9729,"minFilter":9987,"wrapS":10497,"wrapT":10497}])
        for mat, vertices in self.vertices.items():
            if mat in PBR_ASSETS:
                stem, _ = PBR_ASSETS[mat]
                size = "" if name in PBR_HIGH_RES_MODELS else "_1k"
                filenames = [f"{stem}_base{size}.jpg", f"{stem}_normal{size}.jpg", f"{stem}_arm{size}.jpg"]
            else:
                filenames = [f"{mat}-color.png", f"{mat}-normal.png", f"{mat}-orm.png"]
            maps = []
            for filename in filenames:
                maps.append({"index":len(model["textures"])})
                model["textures"].append({"source":len(model["images"]), "sampler":0})
                model["images"].append({"uri":filename})
            material = dict(name=mat, pbrMetallicRoughness=dict(baseColorTexture=maps[0],
                            metallicRoughnessTexture=maps[2]), normalTexture=maps[1], occlusionTexture=maps[2])
            if mat in ("alarm", "exit", "lamp"):
                material["emissiveFactor"] = [1,1,1]
                material["emissiveTexture"] = maps[0]
                material["extensions"] = {"KHR_materials_emissive_strength":{"emissiveStrength":8}}
                model["extensionsUsed"] = ["KHR_materials_emissive_strength"]
            attributes = {}
            for column, attribute in enumerate(("POSITION","NORMAL","TEXCOORD_0")):
                values = [vertex[column] for vertex in vertices]
                start = len(data)
                width = len(values[0])
                for value in values:
                    data.extend(struct.pack(f"<{width}f", *value))
                accessor = dict(bufferView=len(model["bufferViews"]), componentType=5126,
                                count=len(values), type=f"VEC{width}")
                if not column:
                    accessor.update(min=list(map(min, zip(*values))), max=list(map(max, zip(*values))))
                model["bufferViews"].append(dict(buffer=0, byteOffset=start, byteLength=len(data)-start, target=34962))
                attributes[attribute] = len(model["accessors"])
                model["accessors"].append(accessor)
            model["meshes"][0]["primitives"].append(dict(attributes=attributes, material=len(model["materials"])))
            model["materials"].append(material)
        model["buffers"] = [dict(uri=f"{name}.bin", byteLength=len(data))]
        (root / f"{name}.bin").write_bytes(data)
        (root / f"{name}.gltf").write_text(json.dumps(model, separators=(",",":")) + "\n")
