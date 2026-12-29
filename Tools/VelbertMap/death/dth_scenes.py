import json
import random
TARGET = {"hard": (0, 1.5, .9), "site": (0, 1, .8), "dark": (0, 1, .8), "alive": (0, 0, .8), "grow": (0, 0, 1.2)}


def hard():
    m = material("Hard")
    load("Canister", (0, 4.6, 0), 0, 1, m)
    load("Basket", (0, 0, 0), 20, 1, m)
    load("CanisterTorn", (0, -4.6, 0), 0, 1, m)
    load("BasketFallen", (4.6, 0, 0), 90, 1, m)
    load("Sign", (-2.6, 1.8, 0), 170, 1, m)


SITE = json.load(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/death/site_layout.json"))


def place(part, mesh, mat):
    """Layout in Unreal axes (cm, +Y east); this scene has +Y west."""
    x, y, z, yaw = SITE[part]
    return load(mesh, (x / 100, -y / 100, z / 100), -yaw, 1, mat)


def site(lit=True):
    m = material("Hard")
    place("rim", "EarthRim", material("Earth"))
    place("canister", "Canister", m)
    place("basket", "Basket", m)
    place("sign", "Sign", m)
    if lit:
        place("basket", "Embers", material("Hard", 30))
        data = bpy.data.lights.new("fire", "POINT")
        data.color, data.energy, data.shadow_soft_size = (.78, .93, 1), 900, .5
        o = bpy.data.objects.new("fire", data)
        scene_link(o)
        o.location = (SITE["basket"][0] / 100, -SITE["basket"][1] / 100, 4.1)


def scene_link(o):
    bpy.context.scene.collection.objects.link(o)


def alive(near=False):
    m, bark, r = material("Hard"), material("Bark"), random.Random(4)
    place("rim", "EarthRim", material("Earth"))
    place("canister", "CanisterTorn", m)
    load("Knot", (0, 0, 0), 40, 1, material("Knot"))
    place("basket", "BasketFallen", m)
    first = {k: load("Briar_" + k, (0, 0, -50), 0, 1, bark) for k in "ABC"}
    for i in range(70 if not near else 9):
        d, a = 3.1 + 12 * math.sqrt((i + .5) / 70), i * 2.399
        o = first["ABC"[i % 3]].copy()
        scene_link(o)
        o.location, o.rotation_euler = (d * math.cos(a), d * math.sin(a), 0), (0, 0, r.uniform(0, 6.28))
        o.scale = [v * r.uniform(.85, 1.15) * (1.2 - .6 * d / 15) for v in o.scale]


SCENES = {"hard": hard, "site": site, "dark": lambda: site(False), "alive": alive, "grow": lambda: alive(True)}


# ---- round 6: the three stories (sites_layout.py); names site1..3, dead0
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/death")
import sites_layout as SL


def story(site, lit=False, torn=False):
    hard, bark, soil, wood, goods = (material(n) for n in ("Hard", "Bark", "Soil" if site else "SoilOld", "DeadWood", "Story"))
    skins = {"Hard": hard, "Briar": bark, "Soil": soil, "DeadWood": wood, "Story": goods}

    def put(mesh, north, east, yaw, tilt=0, scale=1, *mats):
        bpy.ops.import_scene.fbx(filepath=D + "fbx/SM_VEL_DTH_%s.fbx" % mesh, axis_forward="X", axis_up="Z", use_custom_normals=True)
        for o in list(bpy.context.selected_objects):
            if o.name.startswith("UCX"):
                bpy.data.objects.remove(o)
                continue
            o.location, o.rotation_mode = (north / 100, -east / 100, SL.z(site, north, east) / 100), "XYZ"
            o.rotation_euler, o.scale = (0, math.radians(tilt), math.radians(-yaw)), [v * scale for v in o.scale]
            for i, m in enumerate(mats):                            # slot by slot: clear() would give every face the first one
                o.data.materials[i] = skins[m]
    put("S%d_Soil" % site, 0, 0, 0, 0, 1, "Soil")
    if site == 0:
        return put("CanisterTorn", 0, 0, 90, 0, 1, "Hard")
    put("S%d_Canister%s" % (site, "Torn" if torn else ""), 0, 0, 0, 0, 1, *(["Hard"] if torn else ["Hard", "Briar"]))
    if site == 3:
        put("S3_Shelter", 0, 0, 0, 0, 1, "Story")
    n, e, yaw = SL.PARTS[site]["basket"]
    kind = "" if site == 1 else "S%d_" % site
    put(kind + "Basket" + ("Fallen" if torn else ""), n, e, yaw, 0, 1, "Hard")
    put("Sign", *SL.PARTS[site]["sign"], 1, "Hard")
    for _, mesh, n, e, yaw, scale in SL.ACTORS[site]:
        put(mesh, n, e, yaw, 0, scale, "DeadWood" if "Tree" in mesh else "Story")


for s in (0, 1, 2, 3):
    SCENES["site%d" % s], TARGET["site%d" % s] = (lambda s=s: story(s)), (1, 1, .5)
    SCENES["torn%d" % s], TARGET["torn%d" % s] = (lambda s=s: story(s, torn=True)), (1, 1, .5)
