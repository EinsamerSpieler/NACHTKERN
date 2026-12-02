# SPDX-License-Identifier: MPL-2.0
"""Generate original NK-011 fixtures using Pillow and the pinned Filament cmgen."""
import json
import math
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile

from PIL import Image

ROOT = Path(__file__).resolve().parent
MODELS = ROOT / "models"
CAMERA = "71000000-0000-4000-8000-000000000001"
SETTINGS = dict(environment="studio_ibl.ktx", environment_intensity=26000,
                sun_intensity=42000, shadows=True, ssao=True, tone_mapping="aces")


def write(path, data):
    path.write_text(json.dumps(data, indent=2) + "\n")


def sphere():
    vertices, uv, indices = [], [], []
    rings, slices = 24, 48
    for j in range(rings + 1):
        for i in range(slices + 1):
            u, v = i / slices, j / rings
            theta, phi = math.pi * v, math.tau * u
            vertices.append((math.sin(theta)*math.cos(phi), math.cos(theta), math.sin(theta)*math.sin(phi)))
            uv.append((u, v))
    for j in range(rings):
        for i in range(slices):
            a = j*(slices+1)+i
            b = a+slices+1
            if j:
                indices.extend((a, a+1, b))
            if j < rings-1:
                indices.extend((a+1, b+1, b))
    chunks = [b"".join(struct.pack("<3f", *p) for p in vertices)] * 2
    chunks += [b"".join(struct.pack("<2f", *p) for p in uv), struct.pack(f"<{len(indices)}H", *indices)]
    (MODELS / "sphere.bin").write_bytes(b"".join(chunks))
    views = [dict(buffer=0, byteOffset=sum(map(len,chunks[:i])), byteLength=len(chunk))
             for i, chunk in enumerate(chunks)]
    accessors = [dict(bufferView=i, componentType=5126, count=len(vertices), type=t)
                 for i,t in enumerate(("VEC3","VEC3","VEC2"))]
    accessors[0].update(min=[-1]*3, max=[1]*3)
    accessors.append(dict(bufferView=3,componentType=5123,count=len(indices),type="SCALAR"))
    return dict(asset={"version":"2.0"}, buffers=[dict(uri="sphere.bin",byteLength=sum(map(len,chunks)))],
                bufferViews=views, accessors=accessors, scene=0, scenes=[{"nodes":[0]}],
                nodes=[{"mesh":0}], meshes=[{"primitives":[dict(attributes=dict(POSITION=0,NORMAL=1,TEXCOORD_0=2),
                                                               indices=3,material=0)]}])


def textures():
    for name in ("albedo", "normal", "ao", "emissive", "orm"):
        image = Image.new("RGB", (64, 64))
        for y in range(64):
            for x in range(64):
                tile = (x//8+y//8)%2
                values = {
                    "albedo": (150, 67, 25) if tile else (52, 33, 23),
                    "normal": (128+int(82*math.cos(x*math.tau/8)), 128+int(45*math.sin(y*math.tau/8)), 225),
                    "ao": (45,45,45) if tile else (255,255,255),
                    "emissive": (255,65,6) if x%16<5 else (0,0,0),
                    "orm": (255, 65 if tile else 190, 245 if tile else 80),
                }
                image.putpixel((x,y), values[name])
        image.save(MODELS / f"{name}.png")


def environment():
    cmgen = ROOT.parents[1] / ".deps/filament-v1.81.0/bin/cmgen"
    with tempfile.TemporaryDirectory() as temporary:
        temp = Path(temporary)
        hdr = temp / "studio.hdr"
        with hdr.open("wb") as stream:
            stream.write(b"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 128 +X 256\n")
            for y in range(128):
                for x in range(256):
                    rgb = (0.25, 0.32, 0.43) if y < 64 else (0.12, 0.10, 0.08)
                    if 35 < y < 57 and (x < 27 or 115 < x < 151 or x > 228):
                        rgb = (14, 11, 8) if x < 27 or x > 228 else (5, 9, 15)
                    mantissa, exponent = math.frexp(max(rgb))
                    stream.write(bytes([int(c*mantissa/max(rgb)*256) for c in rgb]+[128+exponent]))
        subprocess.run([cmgen, "--quiet", "--format=ktx", "--size=64", "--ibl-samples=128",
                        f"--deploy={temp}", hdr], check=True)
        shutil.copyfile(next(temp.rglob("*_ibl.ktx")), ROOT / "studio_ibl.ktx")


def material(model, name, color, metal, rough, maps=(), emissive_strength=None):
    material = dict(name=name,pbrMetallicRoughness=dict(baseColorFactor=[*color,1],
                                                     metallicFactor=metal,roughnessFactor=rough))
    model = dict(model, materials=[material], images=[], textures=[])
    for channel in maps:
        index = len(model["images"])
        model["images"].append(dict(uri=f"{channel}.png"))
        model["textures"].append(dict(source=index))
        if channel in ("albedo","orm"):
            key = "baseColorTexture" if channel == "albedo" else "metallicRoughnessTexture"
            material["pbrMetallicRoughness"][key] = dict(index=index)
        else:
            key = dict(normal="normalTexture",ao="occlusionTexture",emissive="emissiveTexture")[channel]
            material[key] = dict(index=index)
    if "emissive" in maps:
        material["emissiveFactor"] = [1,1,1]
    if emissive_strength is not None:
        model["extensionsUsed"] = ["KHR_materials_emissive_strength"]
        material["extensions"] = {"KHR_materials_emissive_strength": {"emissiveStrength": emissive_strength}}
    write(MODELS / f"{name}.gltf", model)


def entity(index, name, position, scale=(1,1,1), model=None, rotation=(0,0,0,1)):
    data = dict(id=f"71000000-0000-4000-8000-{index:012x}",name=name,
                transform=dict(position=position,rotation=rotation,scale=scale))
    if model:
        data["asset"] = f"models/{model}.gltf"
    return data


def scene(name, objects, camera_height, camera_z, span, tilt=0, settings=SETTINGS):
    camera = entity(1,"Camera",(0,camera_height,camera_z),rotation=(math.sin(tilt/2),0,0,math.cos(tilt/2)))
    camera["camera"] = dict(projection="orthographic", fov_degrees=45, ortho_height=span, near=0.1, far=150)
    write(ROOT / f"{name}.json", dict(schema_version=1,rendering=settings,entities=[camera,*objects]))


def main():
    MODELS.mkdir(exist_ok=True)
    textures()
    model = sphere()
    samples = [
        ("ceramic", (0.13,0.44,0.65), 0, 0.23, ()),
        ("chrome", (0.85,0.90,0.97), 1, 0.13, ()),
        ("rust", (1,1,1), 0.6, 0.86, ("albedo","normal","ao")),
        ("painted", (0.8,0.35,0.1), 1, 1, ("orm",)),
        ("signal", (0.08,0.10,0.13), 0, 0.38, ("emissive",)),
        ("rubber", (0.09,0.11,0.12), 0, 0.72, ("normal",)),
    ]
    for spec in samples:
        material(model, *spec)
    material(model, "beacon", (0.08,0.10,0.13), 0, 0.38, ("emissive",), emissive_strength=32)
    cube_root = ROOT.parent / "reference/models"
    cube = json.loads((cube_root / "block.gltf").read_text())
    shutil.copyfile(cube_root / "block.bin", MODELS / "block.bin")
    material(cube,"concrete",(0.24,0.25,0.26),0,0.91)
    material(cube,"steel",(0.19,0.26,0.31),0.83,0.37)
    material(cube,"amber",(0.80,0.25,0.018),0,0.6)
    spheres = [entity(i+2,s[0],((i%3-1)*2.65,(0.5-i//3)*2.65,0),model=s[0]) for i,s in enumerate(samples)]
    scene("materials",spheres,0,12,6.6)
    room = [
        entity(2,"Concrete slab",(0,-0.25,0),(13,0.5,12),"concrete"),
        entity(3,"Rear wall",(0,2.1,-4.7),(13,4.2,0.45),"concrete"),
        entity(4,"Left wall",(-6.3,1.8,-1),(0.4,3.6,7.5),"concrete"),
        entity(5,"Right wall",(6.3,1.8,-1),(0.4,3.6,7.5),"steel"),
    ]
    for x in (-5,-2.5,0,2.5,5):
        room.append(entity(len(room)+2,"Steel column",(x,2.1,-4.25),(0.29,4.2,0.5),"steel"))
    for x,z in ((-3.1,-1.7),(2.6,-2.5),(3.4,1.1)):
        room.append(entity(len(room)+2,"Service cabinet",(x,0.8,z),(1.6,1.6,1.3),"steel"))
        room.append(entity(len(room)+2,"Safety stripe",(x,1.25,z+0.66),(1.55,0.19,0.04),"amber"))
    room.append(entity(len(room)+2,"Test vessel",(0,1.08,-1.6),(1.25,1.08,1.08),"rust"))
    scene("workshop",room,6.4,14,9.3,-0.33,
          settings=dict(SETTINGS, environment_intensity=11000, sun_intensity=23000))
    environment()


if __name__ == "__main__":
    main()
