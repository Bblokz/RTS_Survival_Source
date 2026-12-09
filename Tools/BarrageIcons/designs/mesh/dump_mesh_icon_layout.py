"""Read-only second pass for the mesh action icons: how the exported parts sit together in game.
Dumps static-mesh sockets, skeletal bones (ref pose, component space) and sockets, the components of the Blueprints that
use the parts (SubobjectDataSubsystem), and the referencers of the loose parts; then exports SK_PanzerIV_Turret like
export_mesh_icon_sources.py does. Never saves or modifies any asset.
  UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script="<this file>" -unattended -nullrhi -nosplash -nosound
Out: Saved/MeshIconsPBR/src/layout.json + layout_log.txt (+ src/SK_PanzerIV_Turret/)."""
import json
import os
import sys
import traceback

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
OUT = "D:/UE5Projects/RTS_Survival/Saved/MeshIconsPBR/src"
G = "/Game/RTS_Survival/"
V = G + "Blueprints/GroundVehicles/TrackBasedVehicle/"
STATIC = [V + "Ger_Medium/PanzerIV/Meshes/SM_PanzerIV_Hull", V + "Ger_Medium/PanzerIV/Harvester/Meshes/SM_PZ4Harvester_Hull",
          V + "Ger_Heavy/Tiger/Meshes/SM_Destroyed_Tiger1_Hull", V + "Ger_Heavy/Tiger/Meshes/SM_Destroyed_Tiger1_Turret",
          V + "Ger_Heavy/Tiger/Meshes/SM_Destroyed_Tiger1_EngineDeck",
          G + "Meshes/Props/SandBags/TankWalls/GerMedium/SM_Ger_MediumTank_Wall1",
          V + "Ger_Heavy/JagdPanther/Meshes/SM_JagdPantherRocket", G + "SpecialEffects/Flare/SM_Flare_Parachute",
          G + "SpecialEffects/Flare/SM_Flare_Cartridge"]
SKEL = [V + "Ger_Medium/PanzerIV/Harvester/Meshes/SK_PZ4Harvester_Equipment", V + "Ger_Heavy/JagdPanther/Meshes/SK_JagdPanther_Weapon",
        V + "Ger_Medium/PanzerIV/Meshes/SK_PanzerIV_Tracks", G + "Blueprints/Turrets/German/Medium/PanzerIVTurret/Meshes/SK_PanzerIV_Turret"]
BPS = [V + "Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G", V + "Ger_Medium/PanzerIV/Harvester/Ger_Harvester_PanzerIV"]
REFS_OF = [V + "Ger_Heavy/Tiger/Meshes/SM_Destroyed_Tiger1_Turret", V + "Ger_Heavy/Tiger/Meshes/SM_Destroyed_Tiger1_EngineDeck",
           V + "Ger_Heavy/JagdPanther/Meshes/SM_JagdPantherRocket", V + "Ger_Heavy/JagdPanther/Meshes/SK_JagdPanther_Weapon",
           G + "Meshes/Props/SandBags/TankWalls/GerMedium/SM_Ger_MediumTank_Wall1",
           V + "Ger_Medium/PanzerIV/Harvester/Meshes/Cargo/SM_PZ4Harvester_CrystalsAt100",
           G + "SpecialEffects/Flare/SM_Flare_Parachute"]
LINES = []
RES = {"static_sockets": {}, "bones": {}, "skel_sockets": {}, "bp": {}, "refs": {}}
AR = unreal.AssetRegistryHelpers.get_asset_registry()


def log(t):
    LINES.append(str(t))
    unreal.log("MESHLAYOUT " + str(t))
    with open(os.path.join(OUT, "layout_log.txt"), "w", encoding="utf-8") as h:
        h.write("\n".join(LINES))


def tr(t):
    r = t.rotation.rotator()
    return {"loc": [t.translation.x, t.translation.y, t.translation.z], "rot_pyr": [r.pitch, r.yaw, r.roll],
            "scale": [t.scale3d.x, t.scale3d.y, t.scale3d.z]}


def v3(v):
    return [v.x, v.y, v.z]


def rot(r):
    return [r.pitch, r.yaw, r.roll]


def static_sockets(p):
    sm = unreal.load_asset(p)
    out = []
    for s in sm.get_sockets_by_tag(""):
        out.append({"name": str(s.socket_name), "loc": v3(s.relative_location), "rot_pyr": rot(s.relative_rotation),
                    "scale": v3(s.relative_scale)})
    RES["static_sockets"][sm.get_name()] = out
    log("sockets %s %s" % (sm.get_name(), [(o["name"], [round(x) for x in o["loc"]]) for o in out]))


def skel(p):
    sk = unreal.load_asset(p)
    dm = unreal.DynamicMesh()
    unreal.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh(sk, dm, unreal.GeometryScriptCopyMeshFromAssetOptions(),
                                                                  unreal.GeometryScriptMeshReadLOD())
    bones = []
    try:
        r = unreal.GeometryScript_BoneWeights.get_all_bones_info(dm)
        infos = [x for x in (r if isinstance(r, tuple) else (r,)) if isinstance(x, (list, unreal.Array))][0]
        for b in infos:
            e = {"name": str(b.name), "index": b.index, "parent": b.parent_index}
            for k in ("local_transform", "world_transform"):
                try:
                    e[k] = tr(b.get_editor_property(k))
                except Exception:  # noqa: BLE001
                    pass
            bones.append(e)
    except Exception:  # noqa: BLE001
        log("bones failed %s %s" % (p, traceback.format_exc()))
    RES["bones"][sk.get_name()] = bones
    log("bones %s %s" % (sk.get_name(), [(b["name"], [round(x) for x in b.get("world_transform", {}).get("loc", [0, 0, 0])]) for b in bones][:60]))
    socks = []
    for i in range(sk.num_sockets()):
        s = sk.get_socket_by_index(i)
        socks.append({"name": str(s.socket_name), "bone": str(s.bone_name), "loc": v3(s.relative_location),
                      "rot_pyr": rot(s.relative_rotation), "scale": v3(s.relative_scale)})
    RES["skel_sockets"][sk.get_name()] = socks
    log("skel sockets %s %s" % (sk.get_name(), [(s["name"], s["bone"], [round(x) for x in s["loc"]]) for s in socks]))


def bp(p):
    asset = unreal.load_asset(p)
    if asset is None:
        log("no bp %s" % p)
        return
    sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    handles = sub.k2_gather_subobject_data_for_blueprint(asset)
    comps = []
    names = {}
    for h in handles:
        d = lib.get_data(h)
        names[str(h)] = str(lib.get_variable_name(d))
    for h in handles:
        d = lib.get_data(h)
        o = lib.get_object(d)
        e = {"var": str(lib.get_variable_name(d)), "class": o.get_class().get_name() if o else None}
        try:
            e["parent"] = names.get(str(d.get_editor_property("parent_object_handle")))
        except Exception:  # noqa: BLE001
            pass
        if isinstance(o, unreal.SceneComponent):
            e["loc"] = v3(o.get_editor_property("relative_location"))
            e["rot_pyr"] = rot(o.get_editor_property("relative_rotation"))
            e["scale"] = v3(o.get_editor_property("relative_scale3d"))
            for k in ("attach_socket_name",):
                try:
                    e[k] = str(o.get_editor_property(k))
                except Exception:  # noqa: BLE001
                    pass
        if isinstance(o, unreal.StaticMeshComponent) and o.static_mesh:
            e["mesh"] = o.static_mesh.get_path_name()
        if isinstance(o, unreal.SkinnedMeshComponent):
            try:
                m = o.get_skeletal_mesh_asset()
                e["mesh"] = m.get_path_name() if m else None
            except Exception:  # noqa: BLE001
                pass
        comps.append(e)
    RES["bp"][asset.get_name()] = comps
    for e in comps:
        log("bp %s %s" % (asset.get_name(), e))


def refs(p):
    pkg = p
    try:
        opts = unreal.AssetRegistryDependencyOptions(True, True, True, True, True)
        r = [str(x) for x in AR.get_referencers(pkg, opts)]
    except Exception:  # noqa: BLE001
        r = [str(x) for x in AR.get_referencers(pkg, unreal.AssetRegistryDependencyOptions())]
    RES["refs"][p.rsplit("/", 1)[1]] = r
    log("refs %s %s" % (p.rsplit("/", 1)[1], r))


def run():
    for fn, items in ((static_sockets, STATIC), (skel, SKEL), (refs, REFS_OF), (bp, BPS)):
        for p in items:
            try:
                fn(p)
            except Exception:  # noqa: BLE001
                log("FAILED %s %s %s" % (fn.__name__, p, traceback.format_exc()))
    # Blueprints that reference the wreck / rocket / wall parts: dump them too
    extra = set()
    for k in ("SM_Destroyed_Tiger1_Turret", "SM_JagdPantherRocket", "SK_JagdPanther_Weapon", "SM_Ger_MediumTank_Wall1",
              "SM_PZ4Harvester_CrystalsAt100", "SM_Flare_Parachute"):
        for r in RES["refs"].get(k, [])[:6]:
            data = AR.get_asset_by_object_path(r + "." + r.rsplit("/", 1)[1])
            if data and data.is_valid() and str(data.asset_class_path.asset_name) == "Blueprint":
                extra.add(r)
    for p in sorted(extra):
        try:
            bp(p)
        except Exception:  # noqa: BLE001
            log("FAILED bp %s %s" % (p, traceback.format_exc()))
    with open(os.path.join(OUT, "layout.json"), "w", encoding="utf-8") as h:
        json.dump(RES, h, indent=1, default=str)
    try:
        import export_mesh_icon_sources as E  # noqa: F401  (module runs its MESHES list on import unless ONLY is set)
    except Exception:  # noqa: BLE001
        log("turret export failed %s" % traceback.format_exc())
    log("DONE")


os.environ["MESH_ICON_ONLY"] = "SK_PanzerIV_Turret"
run()
