"""Pictures of the clouds on the processor: the real movement code (cloud_sim.py), the surfaces copied into cloud.osl.
    blender --background --factory-startup -t 6 --python cloud_preview.py -- [part of the picture's name ...]      -> Saved/PurpleFaction/units/clouds/previews/"""
import json, math, os, subprocess, sys
import bpy
import numpy as np
from mathutils import Vector
sys.dont_write_bytecode = True
HERE = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathUnits/clouds/"
OUT = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/clouds/"
os.makedirs(OUT + "previews", exist_ok=True)
ONLY = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
sys.path.insert(0, HERE)
import cloud_shader as S
LODS = {}
P, R, F = "PurpleSwarm", "RustSwarm", "SporeFog"
men = [(-450 + 95 * (k % 2), 470 + 120 * k) for k in range(4)]
# name, clouds [(unit, level, place, settings, ground)], things, distance, pitch, wide
JOBS = [
    ("purple_game", [(P, 1, (0, 0), {}, None)], ["men", "tank"], 30, 56, 960), ("purple_near", [(P, 0, (0, 0), {}, None)], ["men"], 13, 40, 1300),
    ("purple_move", [(P, 1, (100, 0), dict(Velocity=(0, 450, 0)), None)], ["men"], 30, 56, 960), ("purple_wall", [(P, 1, (0, 0), dict(Velocity=(250, 0, 0)), "wall")], ["wall"], 24, 30, 1100),
    ("purple_dive", [(P, 1, (100, 0), dict(Dive=.6, DiveTarget=(-450, 470, 0)), None)], ["men"], 24, 50, 1100), ("purple_burn", [(P, 1, (0, -500), dict(Burn=.45), None), (P, 1, (0, 500), dict(Burn=1.0), None)], ["men"], 30, 56, 960),
    ("purple_health", [(P, 1, (0, -500), dict(Health=.6), None), (P, 1, (0, 500), dict(Health=.25), None)], ["men"], 30, 56, 960),
    ("rust_game", [(R, 1, (0, 0), {}, None)], ["men", "tank"], 30, 56, 960), ("rust_near", [(R, 0, (0, 0), {}, None)], ["men"], 13, 40, 1300),
    ("rust_dive", [(R, 1, (0, 0), dict(Dive=1.0, DiveTarget=(0, 0, 0)), None)], ["men", "tank0"], 24, 56, 1100), ("rust_move", [(R, 1, (100, 0), dict(Velocity=(0, 450, 0)), None)], ["men"], 30, 56, 960),
    ("fog_game", [(F, 1, (0, 0), {}, None)], ["men", "tank", "inside"], 34, 56, 960), ("fog_near", [(F, 0, (0, 0), {}, None)], ["men", "inside"], 16, 35, 1300),
    ("fog_thick", [(F, 1, (0, 0), dict(Veil=.9), None)], ["men", "tank", "inside"], 34, 56, 960),
    ("fog_veils", [(F, 2, (0, (k - 1) * 2700), dict(Veil=v), None) for k, v in enumerate((.35, .55, .9))], ["dusk"], 52, 56, 1600), ("fog_roll", [(F, 2, (0, (k - 1) * 3000), dict(Veil=.9), None) for k in range(3)], ["dusk"], 58, 56, 1600),
    ("fog_low", [(F, 0, (0, 0), {}, None)], ["men", "inside"], 21, 22, 1300),
    ("levels_purple", [(P, k, ((1.5 - k) * 0, (k - 1.5) * 1050), {}, None) for k in range(4)], [], 40, 56, 1500), ("levels_rust", [(R, k, (0, (k - 1.5) * 1050), {}, None) for k in range(4)], [], 40, 56, 1500),
]
JOBS = [j for j in JOBS if not ONLY or any(o in j[0] for o in ONLY)]
def slots(unit): return S.UNITS[unit]["slots"]
sims, n = [], 0
for name, clouds, *_ in JOBS:
    for unit, level, place, own, ground in clouds:
        for slot in slots(unit):
            here = dict(own, Seed=n % 5)
            if "DiveTarget" in here:
                here["DiveTarget"] = [here["DiveTarget"][0] - place[0], here["DiveTarget"][1] - place[1], 0]
            if ground:
                assert tuple(place) == (0, 0)
            sims.append(dict(unit=unit, level=level, time=40 + 3.1 * n, slot=slot, set=here, ground=ground, out=OUT + "sim_%d_%s.npz" % (n, slot)))
        n += 1
json.dump(sims, open(OUT + "jobs.json", "w"))
env = {k: v for k, v in os.environ.items() if not k.startswith("PYTHON")}
print(subprocess.run(["E:/Python11/python.exe", HERE + "cloud_sim.py", OUT + "jobs.json"], capture_output=True, text=True, env=env).stderr[-1500:])
def material(unit, slot, own, time):
    import cycles.osl
    m = bpy.data.materials.new(unit + slot); m.use_nodes = True; t = m.node_tree; N, K, s = t.nodes.new, t.links.new, t.nodes["Principled BSDF"]
    x = N("ShaderNodeScript"); x.mode, x.filepath = "EXTERNAL", HERE + "cloud.osl"; cycles.osl.update_script_node(x, lambda kind, text: print("OSL", kind, text)); assert x.outputs, "cloud.osl"
    master, numbers, colours = slots(unit)[slot]
    x.inputs["Look"].default_value = dict(M_PD_CloudGlass=0, M_PD_CloudRust=1, M_PD_CloudFog=2)[master]
    for key, value in dict(numbers, **own, Time=time).items():
        if key in x.inputs: x.inputs[key].default_value = value
    for key, value in colours.items(): x.inputs[key].default_value = (*value, 1)
    for name in ("Uv", "Paint", "Sheet", "Chance"):
        a = N("ShaderNodeAttribute"); a.attribute_name = name; K(a.outputs["Fac" if name == "Chance" else "Vector"], x.inputs[name])
    K(x.outputs["Colour"], s.inputs["Base Color"]), K(x.outputs["Glow"], s.inputs["Emission Color"]), K(x.outputs["Rough"], s.inputs["Roughness"]), K(x.outputs["Metal"], s.inputs["Metallic"]), K(x.outputs["Alpha"], s.inputs["Alpha"])
    s.inputs["Emission Strength"].default_value = 3.0
    if slot == "Fog": s.inputs["Roughness"].default_value = 1; s.inputs["Specular IOR Level"].default_value = 0
    return m
def cloud(unit, level, slot, place, own, file, time):
    if unit not in LODS: LODS[unit] = json.load(open(OUT + unit + ".json"))["lods"]
    lod, q = LODS[unit][level], np.load(file); keep = np.array(lod["s"]) == list(slots(unit)).index(slot)
    p, t = (q["p"] + [*place, 0]) * [.01, -.01, .01], np.array(lod["t"])[keep]
    used, t = np.unique(t, return_inverse=True); t = t.reshape(-1, 3); p = p[used]
    me = bpy.data.meshes.new(slot); me.from_pydata(p.tolist(), [], t.tolist())
    c = np.array(lod["c"])[used]
    for name, kind, v in (("Uv", "FLOAT_VECTOR", np.c_[np.array(lod["uv"])[used], np.zeros(len(used))]), ("Paint", "FLOAT_VECTOR", c[:, :3]), ("Chance", "FLOAT", c[:, 3]), ("Sheet", "FLOAT_VECTOR", np.c_[np.array(lod["uv1"])[used], np.zeros(len(used))])):
        me.attributes.new(name, kind, "POINT").data.foreach_set("vector" if kind == "FLOAT_VECTOR" else "value", v.astype(np.float32).ravel())
    me.use_auto_smooth, me.auto_smooth_angle = True, math.pi
    me.polygons.foreach_set("use_smooth", np.ones(len(t), bool)); me.normals_split_custom_set_from_vertices((q["n"][used] * [1, -1, 1]).tolist())
    o = bpy.data.objects.new(slot, me); bpy.context.collection.objects.link(o); me.materials.append(material(unit, slot, own, time))
def plain(o, colour, rough=.8):
    m = bpy.data.materials.new("m"); m.use_nodes = True; s = m.node_tree.nodes["Principled BSDF"]; s.inputs["Base Color"].default_value, s.inputs["Roughness"].default_value = (*colour, 1), rough; o.data.materials.append(m); return o
def box(x, y, z, a, b, c, colour):
    bpy.ops.mesh.primitive_cube_add(size=1, location=(x, y, z)); o = bpy.context.object; o.scale = (a, b, c); return plain(o, colour)
def man(x, y):
    bpy.ops.mesh.primitive_cylinder_add(radius=.24, depth=1.5, location=(x / 100, -y / 100, .75)); plain(bpy.context.object, (.23, .22, .15)); bpy.ops.mesh.primitive_uv_sphere_add(radius=.17, location=(x / 100, -y / 100, 1.65)); plain(bpy.context.object, (.4, .28, .2))
def tank(x, y):
    g = (.17, .18, .12); box(x / 100, -y / 100, .95, 5.6, 2.9, 1.0, g), box(x / 100 - .2, -y / 100, 1.85, 2.4, 2.0, .8, g), box(x / 100 + 2.8, -y / 100, 1.9, 3.6, .16, .16, g)
n = 0
for name, clouds, things, distance, pitch, wide in JOBS:
    for o in list(bpy.data.objects): bpy.data.objects.remove(o)
    bpy.context.scene.render.engine, bpy.context.scene.cycles.device, bpy.context.scene.cycles.shading_system = "CYCLES", "CPU", True
    for unit, level, place, own, ground in clouds:
        for slot in slots(unit): cloud(unit, level, slot, place, dict(own, Seed=n % 5), OUT + "sim_%d_%s.npz" % (n, slot), 40 + 3.1 * n)
        n += 1
    if "men" in things: [man(*q) for q in men]
    if "inside" in things: [man(-250 + 70 * k, -260 + 150 * (k % 2)) for k in range(4)]
    if "tank" in things: tank(-150, -850)
    if "tank0" in things: tank(0, 0)
    if "wall" in things: box(3, 0, 2, .5, 14, 4, (.25, .16, .12))
    bpy.ops.mesh.primitive_plane_add(size=300); plain(bpy.context.object, (.13, .12, .10), .9)
    sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN")); sun.data.energy, sun.data.angle, sun.rotation_euler = 4, .02, (math.radians(48), 0, math.radians(35)); bpy.context.collection.objects.link(sun)
    if "dusk" in things:
        for unit, level, place, own, ground in clouds: [man(place[0] - 250 + 200 * k, place[1] - 160 + 160 * k) for k in range(3)]
    sc = bpy.context.scene; sc.world = bpy.data.worlds.new("Sky"); sc.world.use_nodes = True; b = sc.world.node_tree.nodes["Background"]; b.inputs[0].default_value, b.inputs[1].default_value = (.5, .58, .7, 1), .7
    if "dusk" in things: sun.data.energy, sun.data.color, b.inputs[0].default_value, b.inputs[1].default_value = 1.6, (1, .62, .60), (.62, .42, .47, 1), .45      # turns a pale violet as pink as the evening in Paris does
    sc.cycles.use_denoising, sc.cycles.samples, sc.cycles.transparent_max_bounces = True, 24, 16; sc.view_settings.view_transform, sc.view_settings.exposure = "Filmic", .1
    cam = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera")); bpy.context.collection.objects.link(cam); sc.camera = cam; cam.data.angle = math.radians(90 if distance > 20 else 60)
    if distance > 20 and wide <= 1100: cam.data.angle = math.radians(53)          # the middle half of the game's picture, so one pixel here is one there at 1080p
    a, e = math.radians(180), math.radians(pitch); target = Vector((0, 0, 1 if distance > 20 else 1.3))
    cam.location = target + Vector((math.cos(a) * math.cos(e), 0, math.sin(e))) * distance; cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
    sc.render.resolution_x, sc.render.resolution_y, sc.render.filepath = wide, int(wide * .5625), OUT + "previews/" + name + ".png"; bpy.ops.render.render(write_still=True); print("SHOT", name)
for s in sims: os.remove(s["out"])
