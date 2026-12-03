#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Build a deterministic, self-contained NACHTKERN example project."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from modules import Module, textures

EXAMPLES = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("output", type=Path)
out = parser.parse_args().output.resolve()
models = out / "modules"
models.mkdir(parents=True, exist_ok=True)
textures(models)

with tempfile.TemporaryDirectory() as temp:
    audio_dir = Path(temp)
    subprocess.run([sys.executable, EXAMPLES / "audio/workshop.py", audio_dir], check=True)
    audio = json.loads((audio_dir / "workshop-audio.json").read_text())["audio"]
    for source in audio_dir.glob("*.wav"):
        shutil.copyfile(source, out / source.name)
door_sample = Path(__file__).resolve().parent / "assets" / "audio" / "metal-door.mp3"
audio_assets = Path(__file__).resolve().parent / "assets" / "audio"
for sample in (door_sample, audio_assets / "metal-footsteps.mp3", audio_assets / "stone-footsteps.mp3"):
    shutil.copyfile(sample, out / sample.name)
real_footsteps = {
    "concrete": "stone-footsteps.mp3",
    "metal": "metal-footsteps.mp3",
}
for event in audio["events"]:
    if event["name"] == "door":
        event["volume"] = 0.45
        event["variants"] = [{"asset": door_sample.name, "volume": 1.0, "pitch": 1.0}]
    elif event["name"].startswith(("footstep.", "land.")):
        surface = event["name"].split(".")[1]
        if surface in real_footsteps:
            event["volume"] = 0.45
            event["variants"] = [{"asset": real_footsteps[surface], "volume": 1.0, "pitch": 1.0}]
shutil.copyfile(EXAMPLES / "pbr/studio_ibl.ktx", out / "studio_ibl.ktx")

entities = []
lights = []
cameras = {}
modules = set()


def entity(name, position, *, rotation=(0, 0, 0, 1), **components):
    result = dict(id=f"19000000-0000-4000-8000-{len(entities)+1:012x}", name=name,
                  transform=dict(position=position, rotation=rotation, scale=[1, 1, 1]), **components)
    entities.append(result)
    return result


def model(key, mesh):
    mesh.write(models, key)
    modules.add(key)
    return key


def put(name, key, position, shape=None, motion="static", material="concrete", **components):
    if shape:
        components["physics"] = dict(motion=motion, shape="box", dimensions=[v/2 for v in shape])
        components["acoustic_material"] = dict(surface=material,
            absorption=[.12,.22,.33] if material == "concrete" else [.06,.10,.17],
            transmission=[.10,.028,.007] if material == "concrete" else [.18,.056,.013])
    return entity(name, position, asset=f"modules/{key}.gltf", **components)


def slab(name, position, size, material="concrete"):
    key = f"{material}-" + "-".join(str(v) for v in size)
    if key not in modules:
        model(key, Module().box(material, (0,0,0), size))
    acoustic_surface = "concrete" if material in ("concrete", "floor") else "metal"
    return put(name, key, position, size, material=acoustic_surface)


def camera(name, position, yaw=0, pitch=0, listener=False):
    a, b = math.radians(yaw)/2, math.radians(pitch)/2
    rotation = (math.cos(a)*math.sin(b), math.sin(a)*math.cos(b),
                -math.sin(a)*math.sin(b), math.cos(a)*math.cos(b))
    view = entity(name, position, rotation=rotation, camera=dict(projection="perspective", fov_degrees=65,
                  ortho_height=8, near=.06, far=85, exposure=dict(aperture=4, shutter_seconds=.016, iso=250)))
    if listener:
        view["audio_listener"] = {}
    cameras[name] = view["id"]


def spot(name, p, color, intensity, radius, control=None, shadows=False):
    value = dict(name=name, type="spot", position=p, direction=[0,-1,0], color=color, intensity=intensity,
                 range=radius, inner_degrees=22, outer_degrees=52, shadows=shadows)
    if control:
        value["control_entity"] = control
    lights.append(value)


# Sections leave door openings at the control room (-5), machine room (-15)
# and stores (-20). The gate at -10 separates the entry and service wings.
for z in (-2,-6,-10,-14,-18,-22):
    slab("Corridor floor", (0,-.17,z), (4.4,.34,4), "floor")
    slab("Corridor ceiling", (0,5.1 if z == -10 else 3.32,z), (4.4,.34,4))
for x, holes in ((-2.1,[(-6.2,-3.8),(-21.2,-18.8)]),(2.1,[(-16.2,-13.8)])):
    limits = [-24, *(value for hole in sorted(holes) for value in hole), 0]
    for low, high in zip(limits[::2], limits[1::2]):
        slab("Corridor wall", (x,2.4,(low+high)/2), (.28,4.8,high-low))
    for low, high in holes:
        slab("Room lintel", (x,3.54,(low+high)/2), (.3,2.52,high-low))
slab("Entrance bulkhead", (0,1.58,.12), (4.4,3.16,.24))
slab("Exit bulkhead", (0,1.58,-24.12), (4.4,3.16,.24))

for name, x, z in (("Control", -5,-5), ("Machine",5,-15), ("Stores",-5,-20)):
    slab(f"{name} floor", (x,-.17,z), (6,.34,6), "floor")
    slab(f"{name} ceiling", (x,3.32,z), (6,.34,6))
    slab(f"{name} back wall", (x+math.copysign(3,x),1.58,z), (.28,3.16,6))
    for dz in (-3,3):
        slab(f"{name} side wall", (x,1.58,z+dz), (6,3.16,.28))

pipe = Module().pipe("rust", (0,0,0), .13, 3.94)
for z in (-1.84, 0, 1.84):
    pipe.pipe("steel", (0,0,z), .18, .18)
model("flanged-pipe", pipe)
duct = Module().box("steel", (0,0,0), (.48,.34,3.94))
for z in (-1.85, 0, 1.85):
    duct.box("rubber", (0,0,z), (.50,.36,.065))
model("ventilation-duct", duct)
tray = Module().box("rubber", (0,0,0), (.24,.09,3.94))
for i in range(16):
    tray.box("steel",(0,0,-1.875+i*.25),(.29,.12,.038))
model("cable-tray", tray)
for z in (-2,-6,-14,-18,-22):
    put("Flanged steam return", "flanged-pipe", (-1.62,2.76,z))
    put("Supply duct", "ventilation-duct", (1.55,2.76,z))
    put("Cable tray", "cable-tray", (-1.64,2.47,z))

model("fixture", Module().box("steel",(0,0,0),(.6,.12,.54))
      .box("lamp",(0,-.069,0),(.48,.045,.36)))
model("alarm", Module().box("rubber",(0,0,0),(.36,.22,.12))
      .box("alarm",(0,0,.074),(.25,.135,.06)))
for index, z in enumerate((-2.5,-6.8,-12.5,-17,-21.5)):
    put("Ceiling fixture", "fixture", (0,3.04,z))
    spot(f"Corridor fixture {index}", (0,2.92,z), [.65,.78,1], 3500, 6, shadows=index in (0,3))
for z in (-9.3,-23.7):
    put("Red emergency beacon", "alarm", (0,2.62,z))
    spot(f"Emergency pool {z}", (0,2.54,z), [1,.11,.06], 2700, 5)
model("exit-marker", Module().box("steel",(0,0,0),(.82,.30,.095))
      .box("exit",(0,0,.062),(.68,.21,.045))
      .box("rubber",(0,0,.092),(.34,.035,.02))
      .box("rubber",(.13,.05,.092),(.035,.12,.02)))
put("Green egress marker", "exit-marker", (0,2.62,-23.93))

door = Module().box("green",(0,0,0),(3.86,2.32,.22))
for x in (-1.55,-.78,0,.78,1.55):
    door.box("steel",(x,0,.13),(.10,2.28,.06))
for side in (-1,1):
    door.box("paint",(0,-.63,side*.138),(3.8,.18,.055))
    door.box("rubber",(0,0,side*.14),(.48,.14,.08))
model("lift-gate", door)
for x in (-1.99,1.99):
    slab("Gate frame guide", (x,2.35,-10.30), (.16,4.70,.22), "steel")
for z in (-9.72, -10.28):
    slab("Gate pocket fascia", (0,3.58,z), (4.11,2.38,.13), "steel")
slab("Gate housing cap", (0,4.88,-10), (4.13,.14,.65), "steel")
gate = put("Service wing lift gate", "lift-gate", (0,1.17,-10), (3.86,2.32,.22),
           motion="kinematic", material="metal",
           interactable=dict(kind="door", prompt="Service wing gate", locked=True, travel=1.1, lift=2.42))

panel = Module().box("green",(0,0,0),(.91,1.35,.41))
for i in range(9):
    panel.box("steel",(0,-.48+i*.057,.22),(.64,.018,.025))
panel.box("rubber",(0,.38,.224),(.58,.27,.055))
panel.box("exit",(-.11,.38,.261),(.13,.075,.025)).box("alarm",(.11,.38,.261),(.13,.075,.025))
model("control-cabinet", panel)
put("Gate interlock cabinet", "control-cabinet", (-4.2,1.31,-6.5), (.91,1.35,.43), material="metal",
    interactable=dict(kind="switch", target=gate["id"], prompt="Toggle service gate lock"))

target = entity("Work light relay", (0,0,0), interactable=dict(kind="generic", prompt="Work light relay", enabled=False))
put("Machine light cabinet", "control-cabinet", (4.2,1.31,-13.8), (.91,1.35,.43), material="metal",
    interactable=dict(kind="switch", target=target["id"], prompt="Switch machine work light"))
spot("Control pendant", (-5,2.97,-5.7), [.86,.91,1], 5200, 7, shadows=True)
spot("Machine work light", (5,2.97,-15.8), [.80,.89,1], 9500, 8, target["id"], True)
spot("Machine safety light", (5.8,2.77,-16.3), [1,.42,.13], 2900, 7)
spot("Storage pendant", (-4.8,2.97,-20), [1,.77,.53], 4800, 7, shadows=True)
for p in ((-5,3.05,-5.7),(5,3.05,-15.8),(-4.8,3.05,-20)):
    put("Room fixture", "fixture", p)

machine = Module().box("steel",(0,-.64,0),(1.72,.24,1.74))
machine.pipe("green",(0,0,0),.55,1.4)
for z in (-.64,-.42,-.22,0,.22,.42,.64):
    machine.pipe("steel",(0,0,z),.60,.085)
machine.pipe("rust",(0,0,.79),.32,.28).pipe("steel",(0,0,.96),.38,.10)
model("pump", machine)
put("Recirculation pump", "pump", (6.1,.77,-15.5), (1.72,1.54,1.95), material="metal")
grate = Module().box("rubber",(0,-.07,0),(1.34,.10,2.3))
for i in range(19):
    grate.box("steel",(0,0,-1.08+i*.12),(1.34,.043,.039))
for x in (-.66,.66):
    grate.box("steel",(x,0,0),(.06,.046,2.3))
model("service-grate", grate)
put("Steel maintenance grating", "service-grate", (3.55,.02,-15.35), (1.34,.044,2.3), material="metal")

rack = Module()
for y in (-.82,-.25,.34,.90):
    rack.box("steel",(0,y,0),(1.55,.09,.62))
for x in (-.72,.72):
    for z in (-.28,.28):
        rack.box("paint",(x,0,z),(.075,1.98,.075))
model("shelf-rack", rack)
crate = Module().box("green",(0,0,0),(.58,.46,.54))
for x in (-.23,.23):
    crate.box("steel",(x,0,0),(.068,.49,.58))
model("equipment-crate", crate)
for z in (-19.1,-21.3):
    put("Storage rack", "shelf-rack", (-6.6,1,z), (1.55,1.98,.62), material="metal")
    for x in (-7,-6.3):
        put("Stock case", "equipment-crate", (x,.98,z))
put("Carryable equipment case", "equipment-crate", (-3.15,.26,-19.35), (.58,.49,.58), motion="dynamic",
    material="metal", interactable=dict(kind="generic", prompt="Pick up equipment case"))

for name, pos, size in (("entry", (0,.55,-1.8), (1.9,.55,.3)),
                        ("machine", (3.2,.55,-15), (.45,.55,1.1)),
                        ("storage", (-3.2,.55,-20), (.45,.55,1.1)),
                        ("exit", (0,.55,-23.1), (1.9,.55,.5))):
    entity(f"{name.title()} zone", pos, physics=dict(motion="static", shape="box", dimensions=size, sensor=True),
           trigger=dict(events=[f"enter_{name}", f"stay_{name}", f"leave_{name}"]))

for key, name, p, volume in (("machine-hum.wav","Pump motor",(6.3,1.05,-15.5),3.5),
                             ("ventilation.wav","Air handling",(-5.3,2.35,-5.6),3.5)):
    entity(name,p,audio_source=dict(asset=key, bus="ambience", volume=volume, loop=True, stream=True))
audio["gains"] = [1.05, 1, 1, 1.15, 1, 1]
audio["zones"] = [dict(name=name, center=p, half_extents=size, bus="ambience", gain=gain, fade_distance=2)
                  for name,p,size,gain in (
            ("entry-air",(-1,1,-4),(6,2,4),.88),("machine-room",(5,1,-15),(3,2,3),1),
            ("quiet-stores",(-5,1,-20),(3,2,3),.45))]
camera("start", (0,1.65,-.75), listener=True)
camera("corridor", (.35,1.64,-2.1), yaw=-4, pitch=-2)
camera("control", (-3.25,1.65,-4), yaw=23, pitch=-4)
camera("machine", (3.5,1.62,-14.5), yaw=-72, pitch=-8)
camera("storage", (-2.8,1.59,-19.3), yaw=64, pitch=-6)
camera("exit", (0,1.64,-21.3), pitch=-2)
rendering = dict(environment="studio_ibl.ktx", environment_intensity=110, shadows=True, ssao=True,
                 tone_mapping="aces", preset="high", shadow_size=1024, bloom_strength=.32, lights=lights,
                 flashlight=dict(intensity=32000,color=[1,.94,.79],range=15,inner_degrees=12,outer_degrees=27,shadows=True))
scene = dict(schema_version=1, rendering=rendering, audio=audio, entities=entities)
(out / "plant.json").write_text(json.dumps(scene, indent=2) + "\n")
(out / "cameras.json").write_text(json.dumps(cameras, indent=2) + "\n")
files = sorted([*models.glob("*"), *out.glob("*.wav"), *out.glob("*.mp3"), out/"studio_ibl.ktx", out/"plant.json", out/"cameras.json"])
(out/"SHA256SUMS").write_text("".join(
    f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.relative_to(out)}\n" for path in files))
