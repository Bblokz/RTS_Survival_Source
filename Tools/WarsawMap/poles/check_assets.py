"""Reads what is on disk in a fresh process: soldier textures, their materials, corpse libraries, portraits, squads. Changes nothing.
run_headless.sh check_assets.py check"""
import unreal

SQ = "/Game/RTS_Survival/Blueprints/Squads/"
BAD = []


def need(ok, *a):
    if not ok:
        BAD.append(a); unreal.log("POLES WRONG " + " ".join(map(str, a)))


C = unreal.TextureCompressionSettings
n = 0
for who in ("Worker", "Veteran", "Loader", "Courier", "OldWoman", "Zawada"):
    sk = unreal.load_asset(SQ + "Pol/Soldiers/Mesh/SK_WAR_Pole_" + who)
    mats = [m.get_editor_property("material_interface") for m in sk.get_editor_property("materials")]
    for slot, mi in zip(("Cloth", "Kit"), mats):
        need(mi and mi.get_name() == "MI_WAR_Pole_%s_%s" % (who, slot), who, "material", mi)
        used = {str(p.get_editor_property("parameter_info").get_editor_property("name")): p.get_editor_property("parameter_value").get_name() for p in mi.get_editor_property("texture_parameter_values")}
        for kind, comp in (("BC", C.TC_DEFAULT), ("ORM", C.TC_MASKS), ("N", C.TC_NORMALMAP)):
            name = "T_WAR_Pole_%s_%s_%s" % (who, slot, kind); t = unreal.load_asset(SQ + "Pol/Soldiers/Textures/" + name); n += 1
            need(t is not None, name, "does not load")
            if t:
                need(t.get_editor_property("compression_settings") == comp and t.get_editor_property("srgb") == (kind == "BC") and not t.get_editor_property("virtual_texture_streaming")
                     and t.get_editor_property("lod_group") == unreal.TextureGroup.TEXTUREGROUP_CHARACTER and t.blueprint_get_size_x() == 1024, name, "settings", t.blueprint_get_size_x())
                need(name in used.values(), name, "not used by", mi.get_name(), used)
    lib = unreal.load_asset(SQ + "SquadUnits/CorpsePoses/DA_CorpsePoses_Warsaw" + who)
    need(lib is not None, who, "no corpse library")
    if lib:
        src = lib.get_editor_property("SourceMesh")
        need(src is not None and src == sk, who, "library mesh", src)
        poses = lib.get_editor_property("Poses")
        need(len(poses) >= 5, who, "poses", len(poses))
        for p in poses:
            sm = p.get_editor_property("Mesh")
            need(sm and [m.get_editor_property("material_interface") for m in sm.get_editor_property("static_materials")] == mats, who, "pose mesh or its materials", sm)
        unreal.log("POLES %s: %d corpse poses, lods %d" % (who, len(poses), unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem).get_lod_count(sk)))
reg = unreal.AssetRegistryHelpers.get_asset_registry(); reg.scan_paths_synchronous([SQ + "Pol", SQ + "SquadUnits/CorpsePoses"], True)
OLD = [SQ + "Pol/Textures/", SQ + "Pol/Material/MI_", SQ + "Pol/Mesh/"]
opt = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True)
todo, seen = [SQ + "Pol/Squad_Pol_Rifles", SQ + "Pol/Squad_Pol_Support", SQ + "Pol/BP_Solo_Pol_Zawada"] + [SQ + "SquadUnits/CorpsePoses/DA_CorpsePoses_Warsaw" + w for w in ("Worker", "Veteran", "Loader", "Courier", "OldWoman", "Zawada")], set()
while todo:                                          # everything the squads and their corpses reach inside the infantry folder
    p = todo.pop()
    if p in seen:
        continue
    seen.add(p); need(not any(p.startswith(o) for o in OLD), "still used:", p)
    todo += [str(d) for d in (reg.get_dependencies(p, opt) or []) if str(d).startswith(SQ)]
unreal.log("POLES %d packages reached, Polish: %d" % (len(seen), sum("/Pol/" in p for p in seen)))
for p in ("Pol/Squad_Pol_Rifles", "Pol/Squad_Pol_Support", "Pol/BP_Solo_Pol_Zawada"):
    need(unreal.load_asset(SQ + p) is not None, p)
for w in ("Zawada", "Fighter"):
    need(unreal.load_asset("/Game/RTS_Survival/Textures/GameUI/WarsawPortraits/SB_Portrait_Pole" + w) is not None, w, "portrait")
unreal.log("POLES %d textures checked" % n)
unreal.log("POLES DONE OK" if not BAD else "POLES DONE WITH %d FAULTS" % len(BAD))
