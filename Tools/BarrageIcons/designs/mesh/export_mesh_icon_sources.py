"""Read-only export of the game meshes (+ the textures their materials use) for the PBR mesh action icons.

Skeletal FBX export asserts under -nullrhi, so meshes are copied with Geometry Script into a DynamicMesh (LOD0) and
written as OBJ here (metres, Blender axes = Unreal x, -y, z; winding reversed for the mirror; one `usemtl` group per
material slot). Textures: MaterialInstance texture parameters along the parent chain, the base material's texture
parameter defaults and every Texture2D the material packages depend on (asset registry, works without shaders);
written with TextureExporterPNG. Never saves or modifies any asset.

  UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script="<this file>" -unattended -nullrhi -nosplash -nosound
Out: Saved/MeshIconsPBR/src/<mesh>/<mesh>.obj, *.png, manifest.json; Saved/MeshIconsPBR/src/export_log.txt.
"""
import json
import os
import traceback

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/MeshIconsPBR/src"
G = "/Game/RTS_Survival/"
V = G + "Blueprints/GroundVehicles/TrackBasedVehicle/"
MESHES = [
    # radixite
    G + "Blueprints/Resources/Crystals/RadixiteCores/SM_RadixiteCore_1",
    G + "Blueprints/Resources/Crystals/RadixiteCores/SM_RadixiteCore_2",
    G + "Blueprints/Resources/Crystals/SM_Crystal1",
    G + "Blueprints/Resources/Crystals/SM_Crystals1",
    G + "Blueprints/Resources/Crystals/SM_Crystals2",
    G + "Blueprints/Resources/Crystals/SM_Crystals5",
    G + "Blueprints/Resources/Crystals/Chunks/SM_Crystal1_Debris_0",
    G + "Blueprints/Resources/Crystals/Chunks/SM_Crystal1_Debris_1",
    G + "Blueprints/Resources/Crystals/Chunks/SM_Crystal1_Debris_2",
    G + "Blueprints/Resources/Crystals/RadixiteCores/Chunks/SM_RadixiteCore_1_Debris_0",
    G + "Blueprints/Resources/Crystals/RadixiteCores/Chunks/SM_RadixiteCore_1_Debris_1",
    # metal ore
    G + "Blueprints/Resources/Metal/OreMountains/Meshes/SM_OreMetal_Katzengold",
    G + "Blueprints/Resources/Metal/OreMountains/Meshes/SM_OreMetal_Glaskopf",
    G + "Blueprints/Resources/Metal/OreMountains/Meshes/SM_OreMetal_Blutbarren",
    G + "Blueprints/Resources/Metal/OreMountains/Meshes/SM_OreMetal_Gelbguss",
    G + "Blueprints/Resources/Metal/OreMountains/Meshes/Chunks/SM_OreMetal_Katzengold_Debris_0",
    G + "Blueprints/Resources/Metal/OreMountains/Meshes/Chunks/SM_OreMetal_Katzengold_Debris_1",
    G + "Blueprints/Resources/Metal/OreMountains/Meshes/Chunks/SM_OreMetal_Katzengold_Debris_2",
    G + "Blueprints/Resources/Metal/OreMountains/Meshes/Chunks/SM_OreMetal_Glaskopf_Debris_0",
    G + "Blueprints/Resources/Metal/OreMountains/Meshes/Chunks/SM_OreMetal_Glaskopf_Debris_1",
    # harvester (Panzer IV harvester) + cargo
    V + "Ger_Medium/PanzerIV/Harvester/Meshes/SM_PZ4Harvester_Hull",
    V + "Ger_Medium/PanzerIV/Harvester/Meshes/SK_PZ4Harvester_Equipment",
    V + "Ger_Medium/PanzerIV/Harvester/Meshes/Cargo/SM_PZ4Harvester_CrystalsAt100",
    V + "Ger_Medium/PanzerIV/Harvester/Meshes/Cargo/SM_PZ4Harvester_MetalAt100",
    V + "Ger_Medium/PanzerIV/Meshes/SK_PanzerIV_Tracks",
    # vehicle parts
    G + "Blueprints/Environment/ScavengeObjects/VehicleParts/Meshes/SM_ScavObj_VehicleParts1",
    G + "Blueprints/Environment/ScavengeObjects/VehicleParts/Meshes/SM_ScavObj_VehicleParts2",
    G + "Blueprints/Environment/ScavengeObjects/VehicleParts/Meshes/SM_SavObj_VehicleParts3",
    G + "Blueprints/Environment/ScavengeObjects/VehicleParts/Meshes/SM_ScavObj_VehicleParts4",
    # dig in
    G + "Meshes/Props/SandBags/TankWalls/GerMedium/SM_Ger_MediumTank_Wall1",
    G + "Meshes/Props/SandBags/TankWalls/GerMedium/SM_Ger_MediumTank_Wall2",
    G + "Meshes/Props/SandBags/TankWalls/GerMedium/SM_Ger_MediumTank_Wall3",
    G + "Meshes/Props/SandBags/TankWalls/GerLight/SM_Ger_LightTank_Wall1",
    V + "Ger_Medium/PanzerIV/SM_PZIV_G_TrainingPreview",
    V + "Ger_Medium/PanzerIV/Meshes/SM_PanzerIV_Hull",
    G + "Blueprints/Turrets/German/Medium/PanzerIVTurret/Meshes/SK_PanzerIV_Turret",
    # salvage
    V + "Ger_Heavy/Tiger/Meshes/SM_Destroyed_Tiger1_Hull",
    V + "Ger_Heavy/Tiger/Meshes/SM_Destroyed_Tiger1_Turret",
    V + "Ger_Heavy/Tiger/Meshes/SM_Destroyed_Tiger1_EngineDeck",
    # rockets
    V + "Ger_Heavy/JagdPanther/Meshes/SM_JagdPantherRocket",
    V + "Ger_Heavy/JagdPanther/Meshes/SK_JagdPanther_Weapon",
    V + "Ger_Heavy/JagdPanther/SM_JagdPanther_TrainingPreview",
    # infantry weapons
    G + "Blueprints/Squads/InfantryWeapons/German/MP40/Mesh/SM_Ger_InfWeapon_MP40",
    G + "Blueprints/Squads/InfantryWeapons/German/Kar98/Mesh/SM_Ger_InfWeapon_Kar",
    G + "Blueprints/Squads/InfantryWeapons/German/MG34/Meshes/SM_Ger_InfWeapon_MG34",
    G + "Blueprints/Squads/InfantryWeapons/German/STG44/Meshes/SM_Weapon_MP44",
    # flare
    G + "SpecialEffects/Flare/SM_Flare_Parachute",
    G + "SpecialEffects/Flare/SM_Flare_Cartridge",
]
ONLY = [s for s in os.environ.get("MESH_ICON_ONLY", "").split(",") if s]

LINES = []
gs_assets = unreal.GeometryScript_AssetUtils
gs_query = unreal.GeometryScript_MeshQueries
gs_mat = unreal.GeometryScript_Materials
NORMAL_FN = None


def log(text):
    LINES.append(str(text))
    unreal.log("MESHICON " + str(text))
    with open(os.path.join(OUT, "export_log_partial.txt" if ONLY else "export_log.txt"), "w", encoding="utf-8") as handle:
        handle.write("\n".join(LINES))


def pick(result, kind):
    values = result if isinstance(result, tuple) else (result,)
    for value in values:
        if kind is int and isinstance(value, bool):
            continue
        if isinstance(value, kind):
            return value
    raise TypeError("no %s in %r" % (kind, result))


def find_normal_fn(mesh, tid):
    """Probe a per-triangle normal query (names differ between engine versions); None = no normals."""
    cands = []
    for cls_name in ("GeometryScript_Normals", "GeometryScript_MeshQueries"):
        cls = getattr(unreal, cls_name, None)
        if cls is None:
            continue
        for fn_name in dir(cls):
            if "triangle" in fn_name and "normal" in fn_name:
                cands.append((cls_name, fn_name, getattr(cls, fn_name)))
    log("normal candidates %s" % [(c, f) for c, f, _ in cands])
    for c, f, fn in cands:
        for args in ((mesh, tid), (mesh, tid, 0)):
            try:
                r = fn(*args)
                vecs = [v for v in (r if isinstance(r, tuple) else (r,)) if isinstance(v, unreal.Vector)]
                if len(vecs) == 3:
                    log("normals via %s.%s%s" % (c, f, "" if len(args) == 2 else " (+0)"))
                    return lambda m, t, fn=fn, extra=args[2:]: [v for v in fn(m, t, *extra) if isinstance(v, unreal.Vector)]
            except Exception as exc:  # noqa: BLE001
                log("normal probe %s.%s failed: %s" % (c, f, exc))
    return None


def mesh_data(mesh):
    global NORMAL_FN
    positions = unreal.GeometryScript_List.convert_vector_list_to_array(
        pick(gs_query.get_all_vertex_positions(mesh, False), unreal.GeometryScriptVectorList))
    tids = unreal.GeometryScript_List.convert_index_list_to_array(
        pick(gs_query.get_all_triangle_i_ds(mesh), unreal.GeometryScriptIndexList))
    if NORMAL_FN is None and tids:
        NORMAL_FN = find_normal_fn(mesh, tids[0]) or False
    tris = []
    for tid in tids:
        idx = pick(gs_query.get_triangle_indices(mesh, tid), unreal.IntVector)
        try:
            matid = pick(gs_mat.get_triangle_material_id(mesh, tid), int)
        except TypeError:
            matid = 0
        uvs = gs_query.get_triangle_u_vs(mesh, 0, tid)
        uvl = [v for v in uvs if isinstance(v, unreal.Vector2D)] if isinstance(uvs, tuple) else []
        if len(uvl) != 3:
            uvl = [unreal.Vector2D(0, 0)] * 3
        nl = NORMAL_FN(mesh, tid) if NORMAL_FN else None
        tris.append((idx.x, idx.y, idx.z, matid, uvl, nl))
    return positions, tris


def write_obj(path, name, positions, tris, slot_names):
    with open(path, "w", encoding="utf-8") as h:
        h.write("o %s\n" % name)
        for p in positions:
            h.write("v %.5f %.5f %.5f\n" % (p.x / 100.0, -p.y / 100.0, p.z / 100.0))
        k = 1
        cur = None
        for a, b, c, m, uvs, nl in sorted(tris, key=lambda t: t[3]):
            if m != cur:
                cur = m
                h.write("usemtl %s\n" % (slot_names[m] if 0 <= m < len(slot_names) else "slot%d" % m))
            for uv in (uvs[0], uvs[2], uvs[1]):
                h.write("vt %.5f %.5f\n" % (uv.x, 1.0 - uv.y))
            if nl:
                for n in (nl[0], nl[2], nl[1]):
                    h.write("vn %.4f %.4f %.4f\n" % (n.x, -n.y, n.z))
                h.write("f %d/%d/%d %d/%d/%d %d/%d/%d\n" % (a + 1, k, k, c + 1, k + 2, k + 2, b + 1, k + 1, k + 1))
            else:
                h.write("f %d/%d %d/%d %d/%d\n" % (a + 1, k, c + 1, k + 2, b + 1, k + 1))
            k += 3


def bounds(positions):
    xs = [p.x for p in positions]; ys = [p.y for p in positions]; zs = [p.z for p in positions]
    return [min(xs), max(xs), min(ys), max(ys), min(zs), max(zs)]


# ---------------------------------------------------------------- materials / textures
AR = unreal.AssetRegistryHelpers.get_asset_registry()


def deps(package):
    try:
        opts = unreal.AssetRegistryDependencyOptions(True, True, True, True, True)
        return [str(d) for d in AR.get_dependencies(package, opts)]
    except Exception:  # noqa: BLE001
        try:
            return [str(d) for d in AR.get_dependencies(package, unreal.AssetRegistryDependencyOptions())]
        except Exception as exc:  # noqa: BLE001
            log("deps failed %s %s" % (package, exc))
            return []


def textures_from_deps(material, depth=3):
    """Texture2D packages reachable from the material package (through parents and material functions)."""
    seen, out, frontier = set(), [], [material.get_outer().get_name()]
    for _ in range(depth):
        nxt = []
        for pkg in frontier:
            if pkg in seen:
                continue
            seen.add(pkg)
            for d in deps(pkg):
                if not d.startswith("/Game/"):
                    continue
                data = AR.get_asset_by_object_path(d + "." + d.rsplit("/", 1)[1])
                cls = str(data.asset_class_path.asset_name) if data and data.is_valid() else ""
                if cls in ("Texture2D",):
                    out.append(d)
                elif cls in ("Material", "MaterialInstanceConstant", "MaterialFunction", "MaterialFunctionInstance"):
                    nxt.append(d)
        frontier = nxt
    return out


def material_info(material):
    info = {"name": material.get_name(), "path": material.get_path_name(), "chain": [], "tex_params": {},
            "scalars": {}, "vectors": {}, "dep_textures": [], "statics": {}}
    cur = material
    while isinstance(cur, unreal.MaterialInstance):
        info["chain"].append(cur.get_path_name())
        for v in cur.get_editor_property("texture_parameter_values"):
            t = v.get_editor_property("parameter_value")
            n = str(v.get_editor_property("parameter_info").get_editor_property("name"))
            if t is not None and n not in info["tex_params"]:
                info["tex_params"][n] = t.get_path_name()
        for v in cur.get_editor_property("scalar_parameter_values"):
            n = str(v.get_editor_property("parameter_info").get_editor_property("name"))
            info["scalars"].setdefault(n, v.get_editor_property("parameter_value"))
        for v in cur.get_editor_property("vector_parameter_values"):
            n = str(v.get_editor_property("parameter_info").get_editor_property("name"))
            c = v.get_editor_property("parameter_value")
            info["vectors"].setdefault(n, [c.r, c.g, c.b, c.a])
        try:
            sp = cur.get_editor_property("static_parameters")
            for s in sp.get_editor_property("static_switch_parameters"):
                n = str(s.get_editor_property("parameter_info").get_editor_property("name"))
                info["statics"].setdefault(n, s.get_editor_property("value"))
        except Exception:  # noqa: BLE001
            pass
        cur = cur.get_editor_property("parent")
    if isinstance(cur, unreal.Material):
        info["chain"].append(cur.get_path_name())
        mel = unreal.MaterialEditingLibrary
        try:
            for n in mel.get_texture_parameter_names(cur):
                n = str(n)
                if n not in info["tex_params"]:
                    t = mel.get_material_default_texture_parameter_value(cur, n)
                    if t is not None:
                        info["tex_params"][n] = t.get_path_name()
            for n in mel.get_scalar_parameter_names(cur):
                n = str(n)
                info["scalars"].setdefault(n, mel.get_material_default_scalar_parameter_value(cur, n))
            for n in mel.get_vector_parameter_names(cur):
                n = str(n)
                if n not in info["vectors"]:
                    c = mel.get_material_default_vector_parameter_value(cur, n)
                    info["vectors"][n] = [c.r, c.g, c.b, c.a]
        except Exception as exc:  # noqa: BLE001
            log("param defaults failed %s %s" % (cur.get_name(), exc))
    info["dep_textures"] = textures_from_deps(material)
    return info


def export_texture(path, folder):
    tex = unreal.load_asset(path)
    if not isinstance(tex, unreal.Texture2D):
        return None
    fn = os.path.join(folder, tex.get_name() + ".png")
    alt = [os.path.join(folder, tex.get_name() + e) for e in (".exr", ".hdr", ".tga", ".jpg")]
    if not os.path.exists(fn) and not any(os.path.exists(a) for a in alt):
        # TextureExporterPNG asserts (kills the process) on float sources; RenderingLibrary.export_texture2d reads the
        # source image and picks a format that fits (PNG, EXR for float data).
        log("tex %s" % path)
        unreal.RenderingLibrary.export_texture2d(None, tex, folder, tex.get_name() + ".png")
    for a in [fn] + alt:
        if os.path.exists(a):
            fn = a
            break
    ok = os.path.exists(fn)
    return {"file": os.path.basename(fn) if ok else None, "size": [tex.blueprint_get_size_x(), tex.blueprint_get_size_y()],
            "srgb": bool(tex.get_editor_property("srgb")), "compression": str(tex.get_editor_property("compression_settings"))}


# ---------------------------------------------------------------- per mesh
def export_mesh(path):
    asset = unreal.load_asset(path)
    if asset is None:
        log("MISSING %s" % path)
        return
    name = asset.get_name()
    folder = os.path.join(OUT, name)
    os.makedirs(folder, exist_ok=True)
    dm = unreal.DynamicMesh()
    opts = unreal.GeometryScriptCopyMeshFromAssetOptions()
    if isinstance(asset, unreal.StaticMesh):
        opts.apply_build_settings = True
        gs_assets.copy_mesh_from_static_mesh_v2(asset, dm, opts, unreal.GeometryScriptMeshReadLOD(), False)
        slots = [(str(m.material_slot_name), m.material_interface) for m in asset.static_materials]
    else:
        gs_assets.copy_mesh_from_skeletal_mesh(asset, dm, opts, unreal.GeometryScriptMeshReadLOD())
        slots = [(str(m.material_slot_name), m.material_interface) for m in asset.materials]
    positions, tris = mesh_data(dm)
    slot_names = ["%d_%s" % (i, s) for i, (s, _) in enumerate(slots)]
    write_obj(os.path.join(folder, name + ".obj"), name, positions, tris, slot_names)
    man = {"asset": path, "class": asset.get_class().get_name(), "verts": len(positions), "tris": len(tris),
           "bounds_cm_ue": bounds(positions) if positions else None, "normals": bool(NORMAL_FN), "slots": []}
    counts = {}
    for t in tris:
        counts[t[3]] = counts.get(t[3], 0) + 1
    for i, (sname, mat) in enumerate(slots):
        entry = {"slot": slot_names[i], "tris": counts.get(i, 0), "material": None, "textures": {}}
        if mat is not None:
            mi = material_info(mat)
            entry["material"] = mi
            allt = dict(mi["tex_params"])
            for d in mi["dep_textures"]:
                allt.setdefault("dep:" + d.rsplit("/", 1)[1], d)
            for key, tp in allt.items():
                try:
                    r = export_texture(tp, folder)
                    if r:
                        entry["textures"][key] = dict(r, path=tp)
                except Exception as exc:  # noqa: BLE001
                    log("tex export failed %s %s" % (tp, exc))
        man["slots"].append(entry)
    with open(os.path.join(folder, "manifest.json"), "w", encoding="utf-8") as h:
        json.dump(man, h, indent=1, default=str)
    log("OK %s verts %d tris %d slots %s bounds %s" % (name, len(positions), len(tris),
                                                     [(e["slot"], e["tris"], list(e["textures"])) for e in man["slots"]],
                                                     ["%.0f" % b for b in man["bounds_cm_ue"]] if positions else None))


def run():
    os.makedirs(OUT, exist_ok=True)
    for p in MESHES:
        if ONLY and not any(o in p for o in ONLY):
            continue
        try:
            export_mesh(p)
        except Exception:  # noqa: BLE001
            log("FAILED %s %s" % (p, traceback.format_exc()))
    log("DONE")


run()
