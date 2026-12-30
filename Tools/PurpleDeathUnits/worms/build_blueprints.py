"""Makes the Blueprints of the worms and enters them in the async spawner. Can be run again.
Run with run_py.sh. PDW_STEPS (default all but the spawner): earth,dust,mound,stone,burrower,reclaimer,lasher,rootrunner. "spawner" is only for run_spawner.sh, which takes the
lock of that shared Blueprint.

The helpers are those of ../play/build_blueprints.py (everything above its list of steps); everything that decides something is C++
(Source/RTS_Survival/Units/PurpleDeath/Worms)."""
import math
import os
import random
import sys

import unreal

PLAY = "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathUnits/play/build_blueprints.py"
helpers, steps = open(PLAY, encoding="utf-8").read().split("\nfor name, step in dict(crawler=", 1)      # without its list of steps nothing of it runs
exec(compile(helpers, PLAY, "exec"))

STEPS = os.environ.get("PDW_STEPS", "earth,dust,mound,stone,burrower,reclaimer,lasher,rootrunner").split(",")
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathUnits/worms")
import soil_look      # noqa: E402

MOUND = HOME + "/Burrower/SM_PD_RippleMound"
EARTH, RUBBLE, SOIL = HOME + "/Burrower/M_PD_RippleEarth", HOME + "/Burrower/MI_PD_RippleStone", HOME + "/Burrower/NS_PD_SoilBurst"
FLESH = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Materials/Organisms/MI_PD_RootCord"
STONE = HOME + "/Burrower/SM_PD_RippleStone"
ROWS = [("Tank_PD_" + n, n) for n in ("Burrower", "Reclaimer", "Lasher", "RootRunner")]


# ---------------------------------------------------------------------------------------------------- mound
RADIUS, HEIGHT = 110.0, 55.0
LEVELS = ((26, 1.0), (14, .10), (7, .04))                                         # cells across, height in the picture below which it is used


def plates():
    """Middles of the broken plates, always the same ones: (x, y, tilt x, tilt y, lift)."""
    dice = random.Random(7)
    found = []
    while len(found) < 15:
        x, y = dice.uniform(-1, 1), dice.uniform(-1, 1)
        if math.hypot(x, y) < 1 and all(math.hypot(x - p[0], y - p[1]) > .36 for p in found):
            found.append((x, y, dice.uniform(-.22, .22), dice.uniform(-.22, .22), dice.uniform(-.05, .12)))
    return found


def height_at(x, y, middles):
    """@return Height in cm at a place in the unit circle and how much of a crack is there."""
    r = min(1.0, math.hypot(x, y))
    dome = (math.cos(math.pi * r) * .5 + .5) ** .8
    first, second = sorted(((math.hypot(x - p[0], y - p[1]), p) for p in middles), key=lambda q: q[0])[:2]
    crack = max(0.0, 1.0 - (second[0] - first[0]) / .11)
    p = first[1]
    plate = p[4] + p[2] * (x - p[0]) + p[3] * (y - p[1])
    return HEIGHT * dome * (1 + plate - .34 * crack) - (3.0 if r > .97 else 0.0), crack


def soil_at(x, y):
    """@return Vertex colour: R = how much the soil is turned up, G = 1 at the rim, which looks like the ground around it (soil_look.py)."""
    r = min(1.0, math.hypot(x, y) / RADIUS)
    rim = max(0.0, min(1.0, (r - .58) / .3))
    return unreal.LinearColor(max(0.0, min(1.0, (.92 - r) / .4)), rim * rim * (3 - 2 * rim), 0, 1)


def mound_mesh(cells, middles):
    mesh = unreal.DynamicMesh()
    points, cracks = {}, {}
    for i in range(cells + 1):
        for j in range(cells + 1):
            u, v = 2.0 * i / cells - 1, 2.0 * j / cells - 1
            # The square drawn into a circle, so that its rim is round.
            x, y = u * math.sqrt(1 - v * v / 2), v * math.sqrt(1 - u * u / 2)
            z, crack = height_at(x, y, middles)
            points[i, j], cracks[i, j] = (x * RADIUS, y * RADIUS, z), crack
    faces = {0: [], 1: []}
    for i in range(cells):
        for j in range(cells):
            for t in (((i, j), (i + 1, j), (i + 1, j + 1)), ((i, j), (i + 1, j + 1), (i, j + 1))):
                inner = sum(math.hypot(*points[q][:2]) for q in t) / 3 < .8 * RADIUS
                faces[1 if inner and sum(cracks[q] for q in t) / 3 > .55 else 0].append(t)
    for slot, triangles in faces.items():
        index = {}
        for t in triangles:
            for q in t:
                index.setdefault(q, len(index))
        b = unreal.GeometryScriptSimpleMeshBuffers()
        b.vertices = [unreal.Vector(*points[q]) for q in index]
        b.uv0 = [unreal.Vector2D(points[q][0] / 220 + .5, points[q][1] / 220 + .5) for q in index]
        b.vertex_colors = [soil_at(*points[q][:2]) for q in index]
        b.triangles = [unreal.IntVector(index[t[0]], index[t[2]], index[t[1]]) for t in triangles]      # Unreal's front faces run clockwise
        unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(mesh, b, slot)
    return mesh


def still_mesh(path, mesh):
    """A new static mesh that touches nothing, or None."""
    if eal.does_asset_exist(path):
        check(eal.delete_asset(path), "delete old " + path)
    options = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    options.enable_recompute_normals = options.enable_recompute_tangents = True
    options.enable_nanite = options.enable_collision = False
    made = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(mesh, path, options)
    made = made[0] if isinstance(made, tuple) else made
    return made if check(isinstance(made, unreal.StaticMesh), "mesh " + path) else None


def stone():
    """A crooked block as big as two bricks, each side with corners of its own so that its edges stay sharp."""
    dice = random.Random(3)
    corner = {(x, y, z): (x * 14 + dice.uniform(-2.5, 2.5), y * 9 + dice.uniform(-2, 2), z * 7 + dice.uniform(-1.5, 1.5)) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)}
    b = unreal.GeometryScriptSimpleMeshBuffers()
    points, faces, uvs = [], [], []
    for axis in range(3):
        for side in (-1, 1):
            others = [k for k in range(3) if k != axis]
            ring = []
            for p, q in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                key = [0, 0, 0]
                key[axis], key[others[0]], key[others[1]] = side, p, q
                ring.append(corner[tuple(key)])
            u, v = [[ring[k][n] - ring[0][n] for n in range(3)] for k in (1, 2)]
            normal = u[others[0]] * v[others[1]] - u[others[1]] * v[others[0]]                  # its sign along the axis, y counted backwards
            outward = (normal > 0) == ((side > 0) != (axis == 1))
            first = len(points)
            points += ring
            uvs += [(p[others[0]] / 60, p[others[1]] / 60) for p in ring]
            for t in ((0, 1, 2), (0, 2, 3)):
                a, c, d = [first + k for k in t]
                faces.append((a, d, c) if outward else (a, c, d))                                # Unreal's front faces run clockwise
    b.vertices = [unreal.Vector(*p) for p in points]
    b.uv0 = [unreal.Vector2D(*q) for q in uvs]
    b.vertex_colors = [unreal.LinearColor(1, 0, 0, 1)] * len(points)                              # no rim, see soil_look.py
    b.triangles = [unreal.IntVector(*t) for t in faces]
    mesh = unreal.DynamicMesh()
    unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(mesh, b, 0)
    volume = unreal.GeometryScript_MeshQueries.get_mesh_volume_area(mesh)
    print("PDPLAY stone area and volume", volume)
    made = still_mesh(STONE, mesh)
    if made:
        made.set_editor_property("static_materials", [unreal.StaticMaterial(load(RUBBLE), "Stone")])
        save(STONE)


def mound():
    middles = plates()
    levels = [mound_mesh(cells, middles) for cells, _ in LEVELS]
    print("PDPLAY mound area and volume", unreal.GeometryScript_MeshQueries.get_mesh_volume_area(levels[0]))
    made = still_mesh(MOUND, levels[0])
    if not made:
        return
    editor = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    reduction = unreal.EditorScriptingMeshReductionOptions()
    reduction.auto_compute_lod_screen_size = False
    reduction.reduction_settings = [unreal.EditorScriptingMeshReductionSettings(1.0, screen) for _, screen in LEVELS]
    check(editor.set_lods_with_notification(made, reduction, False) == len(LEVELS), "levels of the mound")
    write = unreal.GeometryScriptCopyMeshToAssetOptions()
    write.enable_recompute_normals = write.enable_recompute_tangents = True
    write.replace_materials = write.emit_transaction = False
    for k, level in enumerate(levels):
        lod = unreal.GeometryScriptMeshWriteLOD()
        lod.lod_index = k
        unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(level, made, write, lod)
    made.set_editor_property("static_materials", [unreal.StaticMaterial(load(EARTH), "Earth"), unreal.StaticMaterial(load(FLESH), "Flesh")])
    save(MOUND)
    box = made.get_bounding_box()
    print("PDPLAY mound", [made.get_num_triangles(k) for k in range(editor.get_lod_count(made))], "from", box.min, "to", box.max)
    check(box.max.z > 40 and box.min.z > -6, "the mound stands on the ground")


# ---------------------------------------------------------------------------------------------------- worms
def worm(name, native, anim, box, radius):
    """A vehicle Blueprint as those of Play, with the procedural body of a worm."""
    bp, path = vehicle(name, native, box, radius)
    values(part(bp, "TrackMesh"), anim_class=anim.static_class())
    return bp, path


def burrower():
    bp, path = worm("Burrower", unreal.PDBurrower, unreal.PDWormAnimInstance, (460, 260, 160), 210.0)
    values(part(bp, "Bite"), bite_vfx=effects(cue("Cue_PD_BurrowerBite", "S_PD_Scythe_Strike", .8), hard_impacts()))

    def set_burrower(cdo):
        set_voice(cdo, None, "S_PD_Scythe_Death")
        values(cdo, mound_mesh=load(MOUND), stone_mesh=load(STONE), mound_scale=unreal.Vector(1.1, 1.2, 1.2), soil_burst=load(SOIL))
    finish(bp, path, unreal.PDBurrower, set_burrower)


def simple_worm(name, native, anim, box, radius, bite, death):
    """@param bite Name and wave of the sound of its mouth. @param death Its last sound."""
    bp, path = worm(name, native, anim, box, radius)
    values(part(bp, "Bite"), bite_vfx=effects(cue("Cue_PD_%sBite" % name, bite, .8), hard_impacts()))
    finish(bp, path, native, lambda cdo: set_voice(cdo, None, death))


def reclaimer():
    simple_worm("Reclaimer", unreal.PDReclaimer, unreal.PDWormAnimInstance, (560, 340, 210), 260.0, "S_PD_Tusk_Strike", "S_PD_Tusk_Death")


def lasher():
    simple_worm("Lasher", unreal.PDLasher, unreal.PDWormSnakeAnimInstance, (520, 260, 160), 230.0, "S_PD_Lancet_Strike", "S_PD_Scythe_Death")


def rootrunner():
    simple_worm("RootRunner", unreal.PDRootRunner, unreal.PDWormScrewAnimInstance, (440, 220, 140), 190.0, "S_PD_Tusk_Strike", "S_PD_Quill_Death")


# ---------------------------------------------------------------------------------------------------- spawner
def spawner():
    """Adds or corrects only our own rows."""
    bp = load(SPAWNER)
    cdo = unreal.get_default_object(bp.generated_class())
    have = list(cdo.get_editor_property("SetupMediumGerVehicles"))
    before, changed = len(have), False
    for subtype_name, unit_name in ROWS:
        subtype = member(unreal.TankSubtype, subtype_name)
        unit = load("%s/%s/BP_PD_%s" % (HOME, unit_name, unit_name)).generated_class()
        ours = [r for r in have if r.get_editor_property("tank_subtype") == subtype]
        if len(ours) == 1 and ours[0].get_editor_property("unit_class") == unit:
            continue
        row = unreal.TankTrainingOptionSetup()
        values(row, tank_subtype=subtype, unit_class=unit)
        have, changed = [r for r in have if r.get_editor_property("tank_subtype") != subtype] + [row], True
    if changed:
        bp.modify()
        cdo.set_editor_property("SetupMediumGerVehicles", have)
        print("PDPLAY spawner", before, "->", len(cdo.get_editor_property("SetupMediumGerVehicles")))
        save(SPAWNER)


for name, step in dict(earth=soil_look.earth, dust=soil_look.dust, mound=mound, stone=stone, burrower=burrower, reclaimer=reclaimer, lasher=lasher, rootrunner=rootrunner, spawner=spawner).items():
    if name in STEPS:
        try:
            step()
        except Exception as error:                                                 # the other steps still run
            check(False, "%s: %s %s" % (name, type(error).__name__, error))
print("PDPLAY_DONE step=%s errors=%d" % ("+".join(STEPS), len(fails)))
