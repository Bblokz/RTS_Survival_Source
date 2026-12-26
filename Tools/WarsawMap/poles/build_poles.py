"""Builds the Poles of Warsaw in Unreal from the Blender exports. Idempotent. Needs an editor DLL that knows ESquadSubtype::Squad_Pol_*
and EWeaponName::Blyskawica_9MM / PIAT_83MM, and the UECP plugin (weapon names are literals on graph pins).
    DISABLE=Fab run_headless.sh build_poles.py build [dev]        POLES_ONLY=weapons,units  = only these steps; look = only the bodies
Source art: D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawPoles. Doc: Source/Docs/Environment/WarsawPoles.md
"""
import json
import os
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/poles")
from patient_save import finish, save  # noqa: E402

ART = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawPoles/"
SAVED = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/poles/"
SQ = "/Game/RTS_Survival/Blueprints/Squads/"
HOME = SQ + "Pol"
PROPS = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/Poles"
MASTER = HOME + "/Material/M_WAR_Pole"
LOOK = HOME + "/Soldiers"                     # meshes, materials and textures of the bodies
SOLDIERS = {"Worker": "ger", "Veteran": "ger", "Loader": "rus", "Courier": "fem", "OldWoman": "fem", "Zawada": "fem"}
ELBOW = {"ger": (37.3, -11.9, 126.4), "rus": (37.7, -13.3, 128.0), "fem": (37.3, -11.9, 126.4)}
WEAPONS = HOME + "/Weapons"
INF = SQ + "InfantryWeapons/"
KAR, MOSIN, MG34 = INF + "German/Kar98/Ger_Weapon_Kar98", INF + "Russian/Mosin/Rus_Weapon_Mosin1", INF + "German/MG34/Ger_Weapon_MG34"
BLYSK, PIAT = WEAPONS + "/Pol_Weapon_Blyskawica", WEAPONS + "/Pol_Weapon_PIAT"
BASE_MP40, BASE_KAR, BASE_MG = SQ + "Ger/Barracks_Infantry/LMGSquad/Ger_Inf_Mp40", SQ + "Ger/Barracks_Infantry/JagerTrupp/Ger_Inf_Kar", \
    SQ + "Ger/Barracks_Infantry/LMGSquad/Ger_Inf_MG34"
UNITS = {                                     # blueprint: (copied from, body, weapon, squad subtype of the unit)
    "Pol_Inf_WorkerSmg": (BASE_MP40, "Worker", BLYSK, "Squad_Pol_Rifles"),
    "Pol_Inf_CourierSmg": (BASE_MP40, "Courier", BLYSK, "Squad_Pol_Rifles"),
    "Pol_Inf_LoaderRifle": (BASE_KAR, "Loader", KAR, "Squad_Pol_Rifles"),
    "Pol_Inf_VeteranRifle": (BASE_KAR, "Veteran", MOSIN, "Squad_Pol_Rifles"),
    "Pol_Inf_OldWomanRifle": (BASE_KAR, "OldWoman", KAR, "Squad_Pol_Rifles"),
    "Pol_Inf_LoaderMG": (BASE_MG, "Loader", MG34, "Squad_Pol_Support"),
    "Pol_Inf_WorkerPIAT": (BASE_MP40, "Worker", PIAT, "Squad_Pol_Support"),
    "Pol_Inf_CourierRifle": (BASE_KAR, "Courier", KAR, "Squad_Pol_Support"),
}
SQUADS = {"Squad_Pol_Rifles": ("WorkerSmg", "CourierSmg", "LoaderRifle", "VeteranRifle", "OldWomanRifle"),
          "Squad_Pol_Support": ("LoaderMG", "WorkerPIAT", "VeteranRifle", "CourierRifle", "OldWomanRifle")}
SQUAD_BASE = SQ + "Ger/Barracks_Infantry/LMGSquad/Squad_Ger_LMG"
STATIC = ("WeaponBlyskawica", "WeaponPIAT", "BannerSign", "BannerPlain", "FlagDrape", "FlagSmall", "Armband", "ArmbandTied", "ArmbandCrate", "Bunting", "FlagWind")
VAT_MASTER = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/LivingCity/Materials/M_WAR_LCT_VAT"
SOCKETS = {"WeaponBlyskawica": {"BulletLaunch0": (57.5, 0, 8.2), "BulletOut0": (12.0, 3.0, 9.0)}, "WeaponPIAT": {"Fire": (55.0, 0, 6.2)}}

EAL, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SDS, BFL = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary
SMS, SKS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem), unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
C = unreal.TextureCompressionSettings
FAIL = []


def log(*a):
    unreal.log("POLES " + " ".join(str(x) for x in a))


def fail(*a):
    FAIL.append(" ".join(str(x) for x in a)); log("FAILED", *a)


def setp(obj, **kw):
    for k, v in kw.items():
        obj.set_editor_property(k, v)
    return obj


def import_file(filename, folder, name, options=None):
    t = setp(unreal.AssetImportTask(), filename=filename, destination_path=folder, destination_name=name, replace_existing=True, automated=True, save=False)
    if options is not None:
        t.set_editor_property("options", options)
    elif not filename.lower().endswith(".fbx"):
        t.set_editor_property("factory", unreal.TextureFactory())
    TOOLS.import_asset_tasks([t])
    a = unreal.load_asset(folder + "/" + name)
    if a is None:
        fail("import", filename)
    return a


def texture(filename, folder, name, kind, group):
    t = import_file(filename, folder, name)
    srgb, comp = {"BC": (True, C.TC_DEFAULT), "ORM": (False, C.TC_MASKS), "N": (False, C.TC_NORMALMAP)}[kind]
    setp(t, srgb=srgb, compression_settings=comp, lod_group=group)
    if kind == "N":
        t.set_editor_property("flip_green_channel", False)       # written as DirectX already
    save(folder + "/" + name)


def textures(props=True):
    G = unreal.TextureGroup
    for who in SOLDIERS:
        for slot in ("Cloth", "Kit"):
            for k in ("BC", "ORM", "N"):
                n = "T_WAR_Pole_%s_%s_%s" % (who, slot, k)
                texture(ART + "Textures/" + n + ".png", LOOK + "/Textures", n, k, G.TEXTUREGROUP_CHARACTER)
    if not props:
        return
    for sheet, folder in (("Weapons", WEAPONS + "/Textures"), ("Props", PROPS + "/Textures")):
        for k in ("BC", "ORM", "N"):
            n = "T_WAR_POL_%s_%s" % (sheet, k)
            texture(ART + "Textures/" + n + ".png", folder, n, k, G.TEXTUREGROUP_WORLD)
    texture(ART + "Textures/T_WAR_POL_Flag_BC.png", PROPS + "/Textures", "T_WAR_POL_Flag_BC", "BC", G.TEXTUREGROUP_WORLD)
    for part, ext, comp, group in (("Offset", "exr", C.TC_HDR, G.TEXTUREGROUP_16_BIT_DATA), ("Normal", "png", C.TC_VECTOR_DISPLACEMENTMAP, G.TEXTUREGROUP_8_BIT_DATA)):
        n = "T_WAR_POL_Flag_" + part
        t = import_file(SAVED + "vat/%s.%s" % (n, ext), PROPS + "/Textures", n)
        setp(t, srgb=False, compression_settings=comp, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS, never_stream=True,
             filter=unreal.TextureFilter.TF_NEAREST, lod_group=group, power_of_two_mode=unreal.TexturePowerOfTwoSetting.NONE)
        save(PROPS + "/Textures/" + n)
        size = [t.blueprint_get_size_x(), t.blueprint_get_size_y()]
        log("vat", n, size)
        if size != [171, 480]:
            fail("vat size", n, size)


def instance(path, parent, scalars=None, vectors=None, tex=None, two_sided=None, opaque=None):
    folder, name = path.rsplit("/", 1)
    mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, unreal.load_asset(parent))
    for k, v in (scalars or {}).items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, v)
        if abs(MEL.get_material_instance_scalar_parameter_value(mi, k) - v) > 1e-3:
            fail("scalar", name, k)
    for k, v in (vectors or {}).items():
        MEL.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
        got = MEL.get_material_instance_vector_parameter_value(mi, k)
        if abs(got.r - v[0]) + abs(got.g - v[1]) + abs(got.b - v[2]) > 1e-2:
            fail("vector", name, k)
    for k, v in (tex or {}).items():
        MEL.set_material_instance_texture_parameter_value(mi, k, unreal.load_asset(v))
        got = MEL.get_material_instance_texture_parameter_value(mi, k)
        if got is None or got.get_name() != v.split("/")[-1]:
            fail("texture", name, k)
    if two_sided is not None:
        o = mi.get_editor_property("base_property_overrides")
        o.set_editor_property("override_two_sided", True); o.set_editor_property("two_sided", two_sided)
        if opaque:
            o.set_editor_property("override_blend_mode", True); o.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
        mi.set_editor_property("base_property_overrides", o)
    MEL.update_material_instance(mi)
    save(path)
    return mi


NO_BAND = {"TC_BandShoulder": (0, 0, -1000, 0), "TC_BandElbow": (0, 0, -1100, 0)}


def materials(props=True):
    if not EAL.does_asset_exist(MASTER):      # a copy, because corpses are instanced meshes and the original does not allow those
        EAL.duplicate_asset(SQ + "Ger/EliteInfantry/RailTroopers/Material/M_RailTrooperArmor", MASTER)
    m = unreal.load_asset(MASTER)
    if not m.get_editor_property("used_with_instanced_static_meshes"):
        m.set_editor_property("used_with_instanced_static_meshes", True)
        MEL.recompile_material(m); save(MASTER)
    log("master instanced", m.get_editor_property("used_with_instanced_static_meshes"), "skeletal", m.get_editor_property("used_with_skeletal_mesh"))
    black = SQ + "Ger/Burrowers/Textures/T_BurrowerKumpelKit_E"
    off = {"GlowStrength": 0.0, "TC_BandHelmetRim": -1000.0}
    for who, body in SOLDIERS.items():
        for slot in ("Cloth", "Kit"):
            t = {"T_" + k: "%s/Textures/T_WAR_Pole_%s_%s_%s" % (LOOK, who, slot, k) for k in ("BC", "ORM", "N")}
            t["T_E"] = black
            if slot == "Cloth":               # team colour on the left arm; the white-red armband covers it on the right arm
                s, v = dict(off, TC_BandArmRadius=11.0 if body == "fem" else 12.0, TC_BandHeadY=0.0), {"TC_BandShoulder": (17.7, -9.7, 149.5, 0), "TC_BandElbow": ELBOW[body] + (0,)}
            else:
                s, v = dict(off, TC_BandArmRadius=0.0), NO_BAND
            instance("%s/Material/MI_WAR_Pole_%s_%s" % (LOOK, who, slot), MASTER, s, v, t, two_sided=True if slot == "Kit" else None)
    if not props:
        return
    for sheet, folder in (("Weapons", WEAPONS), ("Props", PROPS)):
        t = {"T_" + k: "%s/Textures/T_WAR_POL_%s_%s" % (folder, sheet, k) for k in ("BC", "ORM", "N")}
        t["T_E"] = black
        instance("%s/Material/MI_WAR_POL_%s" % (folder, sheet), MASTER, dict(off, TC_BandArmRadius=0.0), NO_BAND, t, two_sided=sheet == "Props")
    instance(PROPS + "/Material/MI_WAR_POL_FlagCloth", VAT_MASTER, {"Roughness": 0.92, "Specular": 0.2}, None,
             {"Atlas": PROPS + "/Textures/T_WAR_POL_Flag_BC", "VatOffset": PROPS + "/Textures/T_WAR_POL_Flag_Offset", "VatNormal": PROPS + "/Textures/T_WAR_POL_Flag_Normal"})


def legacy_fbx(on):
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX %d" % (0 if on else 1))


def soldiers():
    skeleton = unreal.load_asset(SQ + "SquadUnits/Skeletons/InfantryMaster_Skeleton")
    physics = unreal.load_asset(SQ + "SquadUnits/Skeletons/PostApocalyptic/Mesh/SK_PostApoSoldier_PhysicsAsset")
    lods = unreal.load_asset(SQ + "SquadUnits/Skeletons/SKLOD_RTS_Infantry")
    for who in SOLDIERS:
        name = "SK_WAR_Pole_" + who
        ui = setp(unreal.FbxImportUI(), import_mesh=True, import_as_skeletal=True, mesh_type_to_import=unreal.FBXImportType.FBXIT_SKELETAL_MESH, import_materials=False,
                  import_textures=False, import_animations=False, create_physics_asset=False, skeleton=skeleton, physics_asset=physics)
        setp(ui.get_editor_property("skeletal_mesh_import_data"), import_morph_targets=False, normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
        legacy_fbx(True)
        try:
            sk = import_file(ART + "Export/%s.fbx" % name, LOOK + "/Mesh", name, ui)
        finally:
            legacy_fbx(False)
        if sk is None:
            continue
        sk.set_editor_property("physics_asset", physics)
        slots = []
        for m in sk.get_editor_property("materials"):
            slot = str(m.get_editor_property("material_slot_name"))
            m.set_editor_property("material_interface", unreal.load_asset("%s/Material/MI_WAR_Pole_%s_%s" % (LOOK, who, slot.rsplit("_", 1)[1])))
            slots.append(m)
        sk.set_editor_property("materials", slots)
        sk.set_editor_property("lod_settings", lods)
        made = SKS.regenerate_lod(sk, 2, False, False)
        save(LOOK + "/Mesh/" + name)
        s = sk.get_editor_property("skeleton")
        log("SK", who, "lods", SKS.get_lod_count(sk), made, [SKS.get_num_verts(sk, i) for i in range(SKS.get_lod_count(sk))], "skeleton", s.get_name() if s else None,
            "physics", sk.get_editor_property("physics_asset").get_name(), [m.get_editor_property("material_interface").get_name() for m in sk.get_editor_property("materials")],
            "height", round(sk.get_bounds().box_extent.z * 2))
        if len(slots) != 2 or s != skeleton:
            fail("SK", who)


def statics():
    info = json.load(open(SAVED + "items_info.json"))
    ui = setp(unreal.FbxImportUI(), import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH)
    setp(ui.get_editor_property("static_mesh_import_data"), combine_meshes=True, auto_generate_collision=False, generate_lightmap_u_vs=False, remove_degenerates=False,
         normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    for kind in STATIC:
        name = "SM_WAR_POL_" + kind
        folder = WEAPONS + "/Mesh" if kind.startswith("Weapon") else PROPS + "/Mesh"
        want = info[name]
        legacy_fbx(True)
        try:
            sm = import_file(ART + "Export/%s.fbx" % name, folder, name, ui)
        finally:
            legacy_fbx(False)
        if sm is None:
            continue
        mats = []
        for i, slot in enumerate(sm.get_editor_property("static_materials")):
            s = str(slot.get_editor_property("imported_material_slot_name")).replace("M_WAR_POL_", "MI_WAR_POL_")
            mi = unreal.load_asset((WEAPONS if s.endswith("Weapons") else PROPS) + "/Material/" + s)
            sm.set_material(i, mi); mats.append(mi.get_name() if mi else None)
        settings = setp(SMS.get_lod_build_settings(sm, 0), use_full_precision_u_vs=True, generate_lightmap_u_vs=False, recompute_normals=False, remove_degenerates=False)
        SMS.set_lod_build_settings(sm, 0, settings)
        sm.set_editor_property("nanite_settings", setp(sm.get_editor_property("nanite_settings"), enabled=False))
        SMS.remove_collisions(sm)
        body = sm.get_editor_property("body_setup")
        if body is not None:
            body.set_editor_property("default_instance", setp(body.get_editor_property("default_instance"), collision_profile_name="NoCollision"))
        if want["tris"] > 2000:
            o = unreal.StaticMeshReductionOptions(); o.set_editor_property("auto_compute_lod_screen_size", False)
            o.set_editor_property("reduction_settings", [unreal.StaticMeshReductionSettings(1.0, 1.0), unreal.StaticMeshReductionSettings(0.35, 0.12)])
            SMS.set_lods(sm, o)
        for n, at in SOCKETS.get(kind, {}).items():
            s = sm.find_socket(n)
            if s is None:
                s = unreal.new_object(unreal.StaticMeshSocket, sm); s.set_editor_property("socket_name", n); sm.add_socket(s)
            s.set_editor_property("relative_location", unreal.Vector(*at))
        if "sweep_cm" in want:                # the bounds hold every frame of the flag; Unreal mirrors Y
            a, b, lo, hi = want["sweep_cm"][:3], want["sweep_cm"][3:], want["lo"], want["hi"]
            setp(sm, positive_bounds_extension=unreal.Vector(max(5.0, b[0] - hi[0]), max(5.0, lo[1] - a[1]), 5.0), negative_bounds_extension=unreal.Vector(5.0, max(5.0, b[1] - hi[1]), 5.0))
        sm.modify()
        save(folder + "/" + name)
        bb = sm.get_bounding_box()
        log("SM", kind, "tris", sm.get_num_triangles(0), "lods", SMS.get_lod_count(sm), "uv", SMS.get_num_uv_channels(sm, 0), mats, "min", [round(v, 1) for v in bb.min.to_tuple()], "max", [round(v, 1) for v in bb.max.to_tuple()],
            "sockets", [n for n in SOCKETS.get(kind, {}) if sm.find_socket(n)])
        if sm.get_num_triangles(0) != want["tris"] or None in mats:
            fail("SM", kind, sm.get_num_triangles(0), want["tris"], mats)


def uecp(action, **kw):
    r = json.loads(unreal.UECPScriptBridge.dispatch("blueprint", action, json.dumps(kw)))
    if r.get("error") or r.get("ok") is False or r.get("success") is False:
        fail("uecp", action, kw.get("node_id"), kw.get("pin_name"), json.dumps(r)[:300])
    return r


def pin(path, graph, title, pin_name, value):
    """Sets the literal on the pin and reads it back."""
    def find():
        for n in uecp("get_graph_snapshot", blueprint_path=path, graph_name=graph).get("nodes", []):
            if (n.get("title") or n.get("class") or "").startswith(title):
                for p in n.get("pins", []):
                    if p["name"] == pin_name:
                        return n.get("id") or n.get("node_id"), p
        return None, None
    node, p = find()
    if node is None:
        return fail("no pin", path.split("/")[-1], title, pin_name)
    if p.get("connected_to"):
        uecp("disconnect_pins", blueprint_path=path, graph_name=graph, node_id=node, pin_name=pin_name)
    uecp("set_pin_default", blueprint_path=path, graph_name=graph, node_id=node, pin_name=pin_name, value=value)
    node, p = find()
    log("pin", path.split("/")[-1], title, pin_name, "=", p.get("default"), "links", len(p.get("connected_to") or []))
    if str(p.get("default")) != value or p.get("connected_to"):
        fail("pin", path.split("/")[-1], pin_name, "is", p.get("default"), "wanted", value)


def component(bp, name):
    for h in SDS.k2_gather_subobject_data_for_blueprint(bp):
        o = BFL.get_object_for_blueprint(BFL.get_data(h), bp)
        if o is not None and o.get_name().startswith(name):
            return o
    return fail("no component", name, bp.get_name())


def duplicate(source, target):
    if not EAL.does_asset_exist(target) and not EAL.duplicate_asset(source, target):
        fail("duplicate", source)
    return unreal.load_asset(target)


def weapons():
    for path, source, mesh, title, enum in ((BLYSK, INF + "German/MP40/Ger_Weapon_MP40", "WeaponBlyskawica", "Make Init Weapon Stat Trace", "Blyskawica_9MM"),
                                            (PIAT, INF + "Russian/Bazooka/Rus_Weapon_Bazooka", "WeaponPIAT", "Make Init Weapon State Projectile", "PIAT_83MM")):
        bp = duplicate(source, path)
        c = component(bp, "StaticMesh")
        log("weapon", path.split("/")[-1], "scale", c.get_editor_property("relative_scale3d"), "was", c.get_editor_property("static_mesh").get_name())
        c.set_editor_property("static_mesh", unreal.load_asset(WEAPONS + "/Mesh/SM_WAR_POL_" + mesh)); c.set_editor_property("override_materials", [])
        cdo = unreal.get_default_object(bp.generated_class())
        for p in ("Weapon Name", "WeaponName"):       # the bazooka takes the name from a variable that each unit sets; mine is fixed
            try:
                log("   variable", p, cdo.get_editor_property(p))
            except Exception:                          # noqa: BLE001 - no such variable on the MP 40
                pass
        pin(path, "EventGraph", title, "WeaponName", enum)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        save(path)


def units():
    for name, (source, body, weapon, subtype) in UNITS.items():
        path = HOME + "/Units/" + name
        bp = duplicate(source, path); bp.modify()
        setp(component(bp, "CharacterMesh0"), skeletal_mesh_asset=unreal.load_asset(LOOK + "/Mesh/SK_WAR_Pole_" + body), override_materials=[])
        component(bp, "Weapon").set_editor_property("child_actor_class", unreal.load_asset(weapon).generated_class())
        component(bp, "Equipment").set_editor_property("static_mesh", None)          # German pack; the kit is part of the body
        pin(path, "UserConstructionScript", "SetUnitSubtype", "NewSquadSubtype", subtype)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        save(path)
        eq = component(bp, "Equipment").get_editor_property("static_mesh")
        log("unit", name, component(bp, "CharacterMesh0").get_editor_property("skeletal_mesh_asset").get_name(), component(bp, "Weapon").get_editor_property("child_actor_class").get_name(), "equipment", eq)


def repoint():
    """Gives the finished soldiers the meshes of LOOK; nothing else of them changes."""
    for path, body in [(HOME + "/Units/" + n, u[1]) for n, u in UNITS.items()] + [(HOME + "/BP_Solo_Pol_Zawada", "Zawada")]:
        bp = unreal.load_asset(path); bp.modify()
        setp(component(bp, "CharacterMesh0"), skeletal_mesh_asset=unreal.load_asset(LOOK + "/Mesh/SK_WAR_Pole_" + body), override_materials=[])
        unreal.BlueprintEditorLibrary.compile_blueprint(bp); save(path)
        log("mesh of", bp.get_name(), component(bp, "CharacterMesh0").get_editor_property("skeletal_mesh_asset").get_path_name())


def look():
    """After a change of the bodies in Blender: everything of the soldiers, nothing of weapons and props. Then bake the corpses again."""
    textures(False); materials(False); soldiers(); repoint()


def squads():
    for name, members in SQUADS.items():
        path = HOME + "/" + name
        bp = duplicate(SQUAD_BASE, path); bp.modify()
        classes = [unreal.load_asset(HOME + "/Units/Pol_Inf_" + m).generated_class() for m in members]
        key = getattr(unreal.SquadSubtype, name.upper())
        pin(path, "UserConstructionScript", "Set Squad Subtype", "Squad Subtype", name)
        for _ in range(2):                    # a compile after the edit of the defaults can drop them
            cdo = unreal.get_default_object(bp.generated_class())
            cdo.set_editor_property("Squad Subtype", key); cdo.set_editor_property("SquadUnitClasses", classes)
            unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        cdo = unreal.get_default_object(bp.generated_class())
        cdo.set_editor_property("Squad Subtype", key); cdo.set_editor_property("SquadUnitClasses", classes)
        save(path)
        log("squad", name, "=", int(key.value) if hasattr(key, "value") else key, cdo.get_editor_property("Squad Subtype"), [c.get_name() for c in cdo.get_editor_property("SquadUnitClasses")])


def leader():
    """Hanna Zawada as one placed soldier (copy of the solo Mosin rifleman), for the brewery yard. Player 1."""
    path = HOME + "/BP_Solo_Pol_Zawada"
    bp = duplicate(SQ + "SoloInfantry/Rus/BP_Solo_Rus_Mosin", path); bp.modify()
    parts = [BFL.get_object_for_blueprint(BFL.get_data(h), bp) for h in SDS.k2_gather_subobject_data_for_blueprint(bp)]
    log("solo parts", [o.get_name() for o in parts if o])
    setp(component(bp, "CharacterMesh0"), skeletal_mesh_asset=unreal.load_asset(LOOK + "/Mesh/SK_WAR_Pole_Zawada"), override_materials=[])
    component(bp, "Weapon").set_editor_property("child_actor_class", unreal.load_asset(BLYSK).generated_class())
    for o in parts:
        if o and isinstance(o, unreal.StaticMeshComponent) and o.get_name().startswith("Equipment"):
            o.set_editor_property("static_mesh", None)
        if o and isinstance(o, unreal.RTSComponent):
            o.set_editor_property("owning_player", 1)
    pin(path, "UserConstructionScript", "Set MySquadSubtype", "MySquadSubtype", "Squad_Pol_Rifles")
    unreal.BlueprintEditorLibrary.compile_blueprint(bp); save(path)
    log("leader", component(bp, "CharacterMesh0").get_editor_property("skeletal_mesh_asset").get_name(), component(bp, "Weapon").get_editor_property("child_actor_class").get_name(), "parent", bp.generated_class().get_name())
    for g in ("UserConstructionScript", "EventGraph"):
        for n in uecp("get_graph_snapshot", blueprint_path=path, graph_name=g).get("nodes", []):
            log("   ", g, n.get("title"), [(q["name"], q.get("default")) for q in n.get("pins", []) if q.get("default") and "Subtype" in q["name"]])


ALL = ("textures", "materials", "soldiers", "statics", "weapons", "units", "squads", "leader")
steps = [s for s in os.environ.get("POLES_ONLY", ",".join(ALL)).split(",") if s]
for step in steps:
    log("== " + step)
    try:
        globals()[step]()
    except Exception as e:                    # noqa: BLE001 - go on, so one run shows every fault
        import traceback
        fail(step, repr(e), traceback.format_exc().replace("\n", " | ")[-700:])
for path in finish():
    fail("not saved, still held by another program:", path)
log("DONE OK" if not FAIL else "DONE WITH %d FAILURES: %s" % (len(FAIL), " ; ".join(FAIL)[:1500]))
