"""Field_BerlinKanal round 7 (owner 2026-12-09): spacious row houses, garden archways, burning ruins with sound,
footprint decals. Editor side of bku_r7_rows.py (r6/rows_<tag>.json); runs in the throwaway BKU editor
(bku_editor_server.py + bku_cmd.py), like bku_r6.

    import bku_r7 as r7
    r7.make_arch()                 # SM/BP_BerlinRuin_G1_GardenArch (FBX from BerlinRuinKit/Model/GardenArch)
    r7.make_foot_mis()             # map-local footprint decal MIs toned to the Berlin ground
    r7.apply_rows7("r7a", prev="r3")
    ... terrain (bku_r6_gen.py), apply_terrain, seating, QA as in round 6 ...
    r7.place_decals("r7a"); r7.place_fires("r7a")
"""
import json
import math

import unreal

import bku_map_build as bb
import bku_r6 as r6

R6 = r6.R6
PFX = r6.PFX                              # BKU_R6_: Row_ (anchored), Garden_ (reseated), GProp_
R7 = "BKU_R7_"                            # decals, fires (placed last, on the final ground)
FOLDER = bb.FOLDER + "R7/"
KIT = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/"
ARCH_FBX = ("D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinRuinKit/Model/GardenArch/FBX/"
            "SM_BerlinRuin_G1_GardenArch.fbx")
MAP_DIR = "/Game/RTS_Survival/Maps/Campaign/EnemyMapObjects/Field_BerlinKanal/"
FOOT_SRC = "/Game/RTS_Survival/Materials/Decals/Footprint/MI_RTS_FootprintDecal_"
FOOT_DIR = MAP_DIR + "Footprint/"
ATM = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Atmosphere/"
FIRE_SOUND = "/Game/RTS_Survival/Sounds/Ambience/Berlin/Spots/S_BerlinSpot_BusFire"
FIRE_ATT = "/Game/RTS_Survival/Sounds/Settings/Ambience/Att_BerlinSpot"
FIRE_LIGHT = dict(intensity=36.0, radius=1150.0, colour=(1.0, 0.50, 0.17), source_radius=45.0)   # atmosphere_place
OLD_DECALS = ("BKU_P4_Decal_rubble_", "BKU_R5_Decal_r5fill_", "BKU_P4_Decal_furniture_debris", "BKU_Decal_debris",
              "BKU_P4_Decal_debris")


def log(t):
    r6.log("r7 " + str(t))


# ================================================================================================= assets
def make_arch():
    """legacy FBX import (Interchange drops UCX) into RuinKit/Meshes, kit materials, then the ruin-kit builder for this
    one piece: its ground hulls (the two piers) become the NavBlock boxes, the arch hull (from 2.55 m) is skipped."""
    import importlib
    import sys
    sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit")
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_as_skeletal", False)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("import_animations", False)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    data = ui.get_editor_property("static_mesh_import_data")
    data.set_editor_property("combine_meshes", True)
    data.set_editor_property("auto_generate_collision", False)
    data.set_editor_property("one_convex_hull_per_ucx", True)
    data.set_editor_property("generate_lightmap_u_vs", False)
    data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    task = unreal.AssetImportTask()
    task.filename = ARCH_FBX
    task.destination_path = KIT + "Meshes"
    task.destination_name = "SM_BerlinRuin_G1_GardenArch"
    task.automated = True
    task.save = False
    task.replace_existing = True
    task.options = ui
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    try:
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    finally:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    mesh = unreal.load_asset(KIT + "Meshes/SM_BerlinRuin_G1_GardenArch")
    if mesh is None:
        raise RuntimeError("arch import made nothing")
    slots = mesh.get_editor_property("static_materials")
    for i in range(len(slots)):
        mesh.set_material(i, unreal.load_asset(KIT + "Materials/" + ("MI_BerlinRuin_Wall" if i == 0 else
                                                                     "MI_BerlinRuin_Rubble")))
    mesh.set_editor_property("light_map_coordinate_index", 1)
    unreal.EditorAssetLibrary.save_loaded_asset(mesh, False)
    body = mesh.get_editor_property("body_setup")
    hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0
    import ruin_blueprints_build as rb
    importlib.reload(rb)
    rep = rb.run(only=["G1_GardenArch"])
    info = rep["blueprints"].get("G1_GardenArch", {})
    log("make_arch: slots %d, hulls %d, bp %s" % (len(slots), hulls, json.dumps(info)[:600]))
    return info


# Berlin ground: grey-brown rubble earth, cooler and paler than the desert city's terracotta. The desert MIs' tints are
# scaled toward the ground (measured below with ground_colour()); Desaturate takes out the rest of the warm cast.
FOOT_CELLS = {"A0_FoundationSlab": "A0_FoundationSlab", "B1_FloorPlanTrace": "B1_FloorPlanTrace",
              "B0_WallBaseSoot": "B0_WallBaseSoot", "B3_GritApron": "B3_GritApron"}
FOOT_TONE = dict(Desaturate=0.8, bed_mul=(1.15, 1.15, 1.17), piece_mul=(1.2, 1.2, 1.22))   # shared MIs: tints 1, desat 0


def make_foot_mis():
    """copies of the shared footprint MIs into the map folder (rule: per-map assets live in the folder named like the
    map), with the warm desert tint pulled to the Berlin rubble ground."""
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mel = unreal.MaterialEditingLibrary
    made = []
    for cell in FOOT_CELLS:
        src_path = FOOT_SRC + cell
        dst_name = "MI_BKU_Foot_" + cell
        dst_path = FOOT_DIR + dst_name
        if unreal.EditorAssetLibrary.does_asset_exist(dst_path):
            mi = unreal.load_asset(dst_path)
        else:
            mi = unreal.EditorAssetLibrary.duplicate_asset(src_path, dst_path)
        if mi is None:
            raise RuntimeError("could not make " + dst_path)
        names = [str(n) for n in mel.get_scalar_parameter_names(mi)]
        if "Desaturate" in names:
            mel.set_material_instance_scalar_parameter_value(mi, "Desaturate", FOOT_TONE["Desaturate"])
        for pname, mul in (("BedTint", FOOT_TONE["bed_mul"]), ("PieceTint", FOOT_TONE["piece_mul"])):
            # absolute (the shared MIs leave both tints at 1), so a re-run does not compound
            mel.set_material_instance_vector_parameter_value(mi, pname, unreal.LinearColor(mul[0], mul[1], mul[2], 1.0))
        unreal.EditorAssetLibrary.save_loaded_asset(mi, False)
        made.append(dst_name)
    log("make_foot_mis: %s" % made)
    return made


# ================================================================================================= rows
def _inside(poly, x, y, grow=0.0):
    return r6._inside(poly, x, y, grow)


def apply_rows7(tag, prev="r3"):
    """bku_r6.apply_rows plus: plan scale sx on ruins and skirts, garden archways (BKU_R6_Garden_Arch_*: they ride the
    terrain like the garden walls), and the old house-rubble decals inside the rebuilt blocks taken out."""
    R = json.load(open(R6 + "rows_%s.json" % tag))
    sub = r6.actors_sub()
    labs = r6.by_label()
    want = {}
    for lab, comp, x, y in R["remove_feet"]:
        want.setdefault(lab, []).append((x, y))
    if prev:
        for f in json.load(open(R6 + "rows_%s.json" % prev))["feet"]:
            short = "%s_%d" % (f["mesh"].replace("SM_BerlinFoot_", ""), f["bucket"])
            for lab in ("BKU_Foot_" + short, PFX + "Foot_" + short):
                want.setdefault(lab, []).append((f["x"], f["y"]))
    feet_gone = 0
    for lab, pts in want.items():
        a = labs.get(lab)
        if a is None:
            continue
        for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            kill = []
            for i in range(c.get_instance_count()):
                t = r6._itf(c, i).translation
                if any(abs(t.x - x) < 5.0 and abs(t.y - y) < 5.0 for x, y in pts):
                    kill.append(i)
            for i in sorted(kill, reverse=True):
                c.remove_instance(i)
            feet_gone += len(kill)
    removed_rows = r6.clear_prefix(PFX + "Row_") + r6.clear_prefix(PFX + "Garden_") + r6.clear_prefix(PFX + "GProp_")
    # old house-rubble decals (laid for the pre-r6 ruin scatter) inside the rebuilt blocks
    L = bb.L()
    regs = [r for r in L["regions"] if r["id"] in {b["id"] for b in R["blocks"]}]
    dec_gone = 0
    for a in r6.all_actors():
        lab = a.get_actor_label()
        if not lab.startswith(OLD_DECALS):
            continue
        p = a.get_actor_location()
        if any(_inside(r["points"], p.x, p.y, 300.0) for r in regs):
            sub.destroy_actor(a)
            dec_gone += 1
    pre = r6.Raster(R6 + "pre_r6_height.raw")
    cur = r6.Raster()
    folder = r6.FOLDER + "Rows/"
    placed = {"ruins": 0, "walls": 0, "arches": 0, "props": 0, "feet": 0, "missing": set()}
    for k, e in enumerate(R["ruins"]):
        cls = r6.bp_class(KIT + "Blueprints/BP_BerlinRuin_" + e["piece"])
        if cls is None:
            placed["missing"].add(e["piece"])
            continue
        sx, sy = e.get("sx", 1.0), e["sy"]
        scale = (sx, sy, 1.0) if abs(sx - 1.0) > 0.002 or abs(sy - 1.0) > 0.002 else None
        a = r6.spawn(cls, "%sRow_%s_%04d" % (PFX, e["piece"], k), folder + e["block"], e["x"], e["y"],
                     pre.z(e["x"], e["y"]), e["yaw"], scale)
        if a is None:
            continue
        comp = a.get_component_by_class(unreal.StaticMeshComponent)
        if comp is not None:
            t = e["tint"]
            comp.set_default_custom_primitive_data_vector4(0, unreal.Vector4(t[0], t[1], t[2], e["soot"]))
        placed["ruins"] += 1
    groups = {}
    for f in R["feet"]:
        groups.setdefault((f["mesh"], f["bucket"]), []).append(f)
    labs = r6.by_label()
    for (mesh, bucket), items in groups.items():
        short = mesh.replace("SM_BerlinFoot_", "")
        a = labs.get("BKU_Foot_%s_%d" % (short, bucket)) or labs.get("%sFoot_%s_%d" % (PFX, short, bucket))
        if a is None:
            a = next((labs.get("BKU_Foot_%s_%d" % (short, b)) for b in range(4)
                      if labs.get("BKU_Foot_%s_%d" % (short, b))), None)
        if a is None:
            a = r6.foot_actor(mesh, bucket)
        if a is None:
            placed["missing"].add(mesh)
            continue
        c = a.get_component_by_class(unreal.InstancedStaticMeshComponent)
        tfs = [unreal.Transform(unreal.Vector(f["x"], f["y"], pre.z(f["x"], f["y"])), unreal.Rotator(0.0, 0.0, f["yaw"]),
                                unreal.Vector(f.get("sx", 1.0), f["sy"], 1.0)) for f in items]
        c.add_instances(tfs, False, True)
        placed["feet"] += len(tfs)
    for k, w in enumerate(R["walls"]):
        cls = r6.bp_class(bb.ENV + "Berlin/GardenWalls/BP_BerlinGarden_" + w["piece"])
        if cls is None:
            placed["missing"].add(w["piece"])
            continue
        sx = w.get("sx", 1.0)
        a = r6.spawn(cls, "%sGarden_%s_%04d" % (PFX, w["piece"], k), folder + w["block"], w["x"], w["y"],
                     cur.z(w["x"], w["y"]), w["yaw"], (sx, 1.0, 1.0) if abs(sx - 1.0) > 0.002 else None)
        if a is None:
            continue
        for comp in a.get_components_by_class(unreal.StaticMeshComponent):
            comp.set_default_custom_primitive_data_vector4(0, unreal.Vector4(*w["cpd"]))
        placed["walls"] += 1
    arch_cls = r6.bp_class(KIT + "Blueprints/BP_BerlinRuin_G1_GardenArch")
    for k, e in enumerate(R.get("arches", [])):
        if arch_cls is None:
            placed["missing"].add("G1_GardenArch")
            break
        a = r6.spawn(arch_cls, "%sGarden_Arch_%04d" % (PFX, k), folder + e["block"], e["x"], e["y"],
                     cur.z(e["x"], e["y"]), e["yaw"])
        if a is None:
            continue
        comp = a.get_component_by_class(unreal.StaticMeshComponent)
        if comp is not None:
            t = e["tint"]
            comp.set_default_custom_primitive_data_vector4(0, unreal.Vector4(t[0], t[1], t[2], e["soot"]))
        placed["arches"] += 1
    blocker = r6.bp_class("/Game/RTS_Survival/Blueprints/Nav/BlockingActors/RTS_BP_NavBlocker_CharOnly")
    for k, p in enumerate(R["props"]):
        cls = r6.bp_class(p["bp"])
        if cls is None:
            placed["missing"].add(p["bp"])
            continue
        z = cur.z(p["x"], p["y"])
        s = (p["s"], p["s"], p["s"])
        a = r6.spawn(cls, "%sGProp_%s_%04d" % (PFX, p["kind"], k), folder + p["block"], p["x"], p["y"], z, p["yaw"], s)
        if a is not None and p["kind"] == "tree" and blocker is not None:
            r6.spawn(blocker, "%sGProp_NavBlock_%04d" % (PFX, k), folder + p["block"], p["x"], p["y"], z, p["yaw"], s)
        placed["props"] += 1
    placed["missing"] = sorted(placed["missing"])
    log("apply_rows7 %s (prev %s): skirt instances removed %d, old r6 rows %d, old rubble decals %d; placed %s" % (
        tag, prev, feet_gone, removed_rows, dec_gone, placed))
    return placed


# ================================================================================================= decals
def skirts_no_decals():
    """the rubble skirts take no decals (as on Field_DesertFelsentor): the footprint slab runs under them."""
    n = 0
    for a in r6.all_actors():
        if a.get_actor_label().startswith(("BKU_Foot_", PFX + "Foot_")):
            for c in a.get_components_by_class(unreal.StaticMeshComponent):
                if c.get_editor_property("receives_decals"):
                    c.set_editor_property("receives_decals", False)
                    n += 1
    log("skirts_no_decals: %d components" % n)
    return n


def place_decals(tag):
    """footprint decals (DesertFelsentor pass 8 recipe: rotation (0, -90, yaw), DecalSize = (relief half + 80, sv / 2,
    su / 2), DecalColor (1, g, mirror ? 0 : 1, a)) and the new house-rubble decals, on the current ground."""
    R = json.load(open(R6 + "rows_%s.json" % tag))
    n_old = r6.clear_prefix(R7 + "FootDecal_") + r6.clear_prefix(R7 + "Decal_")
    ground = r6.Raster()
    mats, missing, nf, nr = {}, set(), 0, 0
    for k, e in enumerate(R.get("foot_decals", [])):
        m = mats.get(e["mat"]) or mats.setdefault(e["mat"], unreal.load_asset(e["mat"]))
        if m is None:
            missing.add(e["mat"])
            continue
        ya = math.radians(e["yaw"])
        ru, rv = math.cos(ya), math.sin(ya)
        du, dv = -rv, ru
        zs = [ground.z(e["x"] + ru * e["su"] * fu + du * e["sv"] * fv, e["y"] + rv * e["su"] * fu + dv * e["sv"] * fv)
              for fu in (-0.5, 0.0, 0.5) for fv in (-0.5, 0.0, 0.5)]
        zc = (max(zs) + min(zs)) / 2.0
        depth = (max(zs) - min(zs)) / 2.0 + 80.0
        a = r6.spawn(unreal.DecalActor, "%sFootDecal_%s_%04d" % (R7, e["key"], k), FOLDER + "FootDecals/" + e["key"],
                     e["x"], e["y"], zc, e["yaw"])
        if a is None:
            continue
        a.set_actor_rotation(unreal.Rotator(0.0, -90.0, e["yaw"]), True)
        comp = a.decal
        comp.set_decal_material(m)
        comp.set_editor_property("decal_size", unreal.Vector(depth, e["sv"] / 2.0, e["su"] / 2.0))
        comp.set_editor_property("sort_order", e["sort"])
        comp.set_editor_property("decal_color", unreal.LinearColor(1.0, e["g"], 0.0 if e["mirror"] else 1.0, e["a"]))
        comp.set_fade_screen_size(0.002)
        nf += 1
    for k, e in enumerate(R.get("rubble_decals", [])):
        m = mats.get(e["mat"]) or mats.setdefault(e["mat"], unreal.load_asset(e["mat"]))
        if m is None:
            missing.add(e["mat"])
            continue
        z = ground.z(e["x"], e["y"])
        a = r6.spawn(unreal.DecalActor, "%sDecal_%s_%04d" % (R7, e["kind"], k), FOLDER + "RubbleDecals",
                     e["x"], e["y"], z + 20.0, e["yaw"])
        if a is None:
            continue
        a.set_actor_rotation(unreal.Rotator(0.0, -90.0, e["yaw"]), True)
        comp = a.decal
        comp.set_decal_material(m)
        comp.set_editor_property("decal_size", unreal.Vector(e.get("depth", 160.0), e["half"], e["half"]))
        comp.set_editor_property("sort_order", e.get("sort", 3))
        r_, g_, b_, al = e["color"]
        comp.set_editor_property("decal_color", unreal.LinearColor(r_, g_, b_, al))
        comp.set_fade_screen_size(0.003)
        nr += 1
    log("place_decals %s: removed %d, footprint %d, rubble %d, missing %s" % (tag, n_old, nf, nr, sorted(missing)))
    return nf, nr


# ================================================================================================= fires
def _setup_light(comp, function):
    comp.set_editor_property("intensity_units", unreal.LightUnits.UNITLESS)
    comp.set_intensity(FIRE_LIGHT["intensity"])
    comp.set_attenuation_radius(FIRE_LIGHT["radius"])
    c = FIRE_LIGHT["colour"]
    comp.set_light_color(unreal.LinearColor(c[0], c[1], c[2], 1.0))
    comp.set_cast_shadows(False)
    comp.set_editor_property("source_radius", FIRE_LIGHT["source_radius"])
    comp.set_editor_property("use_inverse_squared_falloff", False)
    comp.set_editor_property("light_falloff_exponent", 2.4)
    comp.set_editor_property("affect_translucent_lighting", False)
    comp.set_editor_property("indirect_lighting_intensity", 0.0)
    comp.set_editor_property("volumetric_scattering_intensity", 0.0)
    comp.set_editor_property("specular_scale", 0.3)
    comp.set_light_function_material(function)
    comp.set_editor_property("disabled_brightness", 0.5)


def place_fires(tag):
    """per fire: NiagaraActor NS_BerlinAtmo_Fire_Ruin (safe off Ger_Berlin: it does not read the district mask), a
    flickering PointLight (MI_LF_BerlinAtmo_Flame_<phase>), and on every SOUND_SPACING-th fire an AmbientSound with
    the Berlin bus-fire loop (crackle, pops) and Att_BerlinSpot. Labels BKU_R7_Fire_NN(_Light|_Snd)."""
    R = json.load(open(R6 + "rows_%s.json" % tag))
    n_old = r6.clear_prefix(R7 + "Fire_")
    system = unreal.load_asset(ATM + "NS_BerlinAtmo_Fire_Ruin")
    sound = unreal.load_asset(FIRE_SOUND)
    att = unreal.load_asset(FIRE_ATT)
    functions = [unreal.load_asset(ATM + "MI_LF_BerlinAtmo_Flame_%d" % i) for i in range(6)]
    if system is None or sound is None:
        raise RuntimeError("fire assets missing: %s %s" % (system, sound))
    ground = r6.Raster()
    n = ns = 0
    for k, f in enumerate(R.get("fires", [])):
        z = ground.z(f["x"], f["y"])
        a = r6.spawn(unreal.NiagaraActor, "%sFire_%02d" % (R7, k), FOLDER + "Fires", f["x"], f["y"], z + 10.0, 0.0,
                     (f["scale"],) * 3)
        if a is None:
            continue
        nc = a.get_component_by_class(unreal.NiagaraComponent)
        nc.set_asset(system)
        nc.set_editor_property("auto_activate", True)
        light = r6.spawn(unreal.PointLight, "%sFire_%02d_Light" % (R7, k), FOLDER + "Fires", f["x"], f["y"], z + 180.0, 0.0)
        if light is not None:
            _setup_light(light.light_component, functions[f["phase"] % 6])
        if f["sound"] and sound is not None:
            s = r6.spawn(unreal.AmbientSound, "%sFire_%02d_Snd" % (R7, k), FOLDER + "Fires", f["x"], f["y"], z + 100.0, 0.0)
            if s is not None:
                ac = s.get_component_by_class(unreal.AudioComponent)
                ac.set_sound(sound)
                ac.set_editor_property("auto_activate", True)
                if att is not None:
                    ac.set_editor_property("attenuation_settings", att)
                ns += 1
        n += 1
    log("place_fires %s: removed %d, fires %d, sound loops %d" % (tag, n_old, n, ns))
    return n, ns


# ================================================================================================= nav probe
def interior_access(tag, n=6, inset=120.0):
    """walkable share of every house footprint on the Character navmesh: an n x n grid inside the rect (inset from its
    edges) projected to the navmesh with a small extent; a sample counts when the navmesh lies within 40 cm sideways
    and 120 cm up/down. Reports the mean share and how many houses have >= 25 % walkable floor."""
    R = json.load(open(R6 + "rows_%s.json" % tag))
    char = next((d for d in r6.all_actors() if isinstance(d, unreal.RecastNavMesh) and
                 d.get_actor_label().endswith("Character")), None)
    items = []
    for _bid, q in R["rects"]:
        (ax, ay), (bx, by), _c, (dx, dy) = q
        items.append(((ax, ay), (dx - ax, dy - ay), (bx - ax, by - ay)))
    ground = r6.Raster()
    ext = unreal.Vector(40.0, 40.0, 120.0)
    shares = []
    for (ax, ay), (ux, uy), (vx, vy) in items:
        lu, lv = math.hypot(ux, uy), math.hypot(vx, vy)
        hit = tot = 0
        for i in range(n):
            for j in range(n):
                fu = (inset + (lu - 2 * inset) * (i + 0.5) / n) / lu
                fv = (inset + (lv - 2 * inset) * (j + 0.5) / n) / lv
                x, y = ax + ux * fu + vx * fv, ay + uy * fu + vy * fv
                pt = unreal.Vector(x, y, ground.z(x, y) + 30.0)
                got = unreal.NavigationSystemV1.project_point_to_navigation(r6.world(), pt, char, None, ext)
                tot += 1
                if got is not None and math.hypot(got.x - x, got.y - y) < 41.0:
                    hit += 1
        shares.append(hit / float(tot))
    res = {"houses": len(shares), "mean_walkable": round(sum(shares) / max(1, len(shares)), 3),
           "with_25pct": sum(1 for v in shares if v >= 0.25), "with_50pct": sum(1 for v in shares if v >= 0.5)}
    log("interior_access %s: %s" % (tag, res))
    return res


def restore_outside(dump_tag="pre_r7", margin=2500.0, rebuilt_tag="r7a", dry=False):
    """put every actor that lies more than `margin` from the rebuilt blocks back to its transform in r6/dump_<tag>.json.
    The round-6 seating helpers run map-wide (seat_props, heap_float_qa(fix), seat_trees_worst); outside the rebuilt
    blocks the terrain did not change, so anything they moved there (church tower-shaft fills, bridge wedges, re-rolled
    trees) goes back exactly."""
    D = {e["label"]: e for e in json.load(open(R6 + "dump_%s.json" % dump_tag))}
    R = json.load(open(R6 + "rows_%s.json" % rebuilt_tag))
    regs = [r for r in bb.L()["regions"] if r["id"] in {b["id"] for b in R["blocks"]}]
    moved = []
    for a in r6.all_actors():
        lab = a.get_actor_label()
        e = D.get(lab)
        if e is None or lab.startswith((PFX + "Row_", PFX + "Garden_", PFX + "GProp_", R7)):
            continue
        l = a.get_actor_location()
        if any(_inside(r["points"], l.x, l.y, margin) for r in regs):
            continue
        r = a.get_actor_rotation()
        s = a.get_actor_scale3d()
        (x, y, z), (rr, pp, yy), (sx, sy, sz) = e["loc"], e["rot"], e["scale"]
        dl = max(abs(l.x - x), abs(l.y - y), abs(l.z - z))
        dr = max(abs((r.roll - rr + 180) % 360 - 180), abs((r.pitch - pp + 180) % 360 - 180),
                 abs((r.yaw - yy + 180) % 360 - 180))
        ds = max(abs(s.x - sx), abs(s.y - sy), abs(s.z - sz))
        if dl > 0.5 or dr > 0.05 or ds > 0.001:
            moved.append((lab, round(dl, 1), round(dr, 2)))
            if not dry:
                a.set_actor_location(unreal.Vector(x, y, z), False, True)
                a.set_actor_rotation(unreal.Rotator(rr, pp, yy), True)
                a.set_actor_scale3d(unreal.Vector(sx, sy, sz))
    moved.sort(key=lambda m: -m[1])
    log("restore_outside%s: %d actors back to dump_%s, biggest %s" % (" (dry)" if dry else "", len(moved), dump_tag,
                                                                       moved[:12]))
    return moved
