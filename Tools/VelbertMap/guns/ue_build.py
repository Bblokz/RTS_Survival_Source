"""Velbert, package guns: textures, material instances, meshes, Blueprints. Commandlet, rerunnable, saves only below HOME.

    python Source/Tools/VelbertMap/run_locked.py ue vel-guns --debuggame -- sh .../guns/ue.sh .../guns/ue_build.py build [VG_STEPS=materials,meshes,blueprints | audit] [VG_ONLY=name,name]
Needs the C++ classes AVelbertCapturePost and AVelbertGunPlace for the step blueprints. Last line: VELGUNS RESULT OK | FAIL [...]
"""
import json
import os
import time
import sys
import traceback

import unreal

TOOLS = "D:/UE5Projects/RTS_Survival/Source/Tools/"
sys.path[:0] = [TOOLS + "BerlinMap/ruinkit", TOOLS + "WallChunks"]
import cover_build as cb  # noqa: E402
import make_wall_holes_material as WH  # noqa: E402
import ruin_blueprints_build as rb  # noqa: E402

SRC = "V:/RR_Velbert/guns/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Guns"
MATS, TEXS, MESHES = HOME + "/Materials", HOME + "/Textures", HOME + "/Meshes"
MASTER = "/Game/RTS_Survival/Blueprints/Environment/Paris/Streets/Materials/M_ParisStreets"
BANK = "/Game/RTS_Survival/Blueprints/Environment/Trenches/FieldTrench/Materials/M_FieldTrench_Bank"
TRIAL = bool(os.environ.get("VG_TRIAL"))
if TRIAL:                                                                                   # a folder that no map uses: try first, then install.sh
    MESHES = HOME + "/Trial"
SOIL = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Terrain/Textures/T_VEL_Field_"    # of package terrain, read only
PLACEHOLDER = "/Engine/BasicShapes/Cube"
EAL, MEL, SDL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.SubobjectDataBlueprintFunctionLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
ONLY = [n for n in os.environ.get("VG_ONLY", "").split(",") if n]
STEPS = os.environ.get("VG_STEPS", "materials,soft,meshes,blueprints").split(",")
KIT = json.load(open(SRC + "kit.json"))
IN_FBX = json.load(open(SRC + "fbx_slots.json"))                                              # triangles per material name, written by fbx_slots.py
PRE = "SM_VEL_GUN_"
ATLAS = {"Bunker": 2048, "Tower": 2048, "Works": 2048, "Machines": 1024, "Duds": 1024}
WANT_ATLAS = [a for a in os.environ.get("VG_ATLAS", "").split(",") if a] or list(ATLAS)          # VG_ATLAS=Duds: only these textures and materials
TRIABLE = ("Works", "Machines", "Duds")                                                     # the other two have a _WallHoles twin that is built in the live folder
GLOW = 7.0
FAILS = []


def log(text):
    unreal.log_warning("VELGUNS " + str(text))


def load(path):
    asset = unreal.load_asset(path)
    if asset is None:
        raise RuntimeError("missing " + path)
    return asset


def may_write(path):
    """In a trial only the trial folder; into the live folder only while main's installation window names this package."""
    if TRIAL:
        return path.startswith(HOME + "/Trial/")
    try:
        return "vel-guns" in open("V:/RR_Velbert/locks/install_window.txt").read().split()
    except OSError:
        return False


def guard():
    """Refuses before anything is touched: some helpers save by themselves."""
    if TRIAL:
        bad = [q for q in STEPS if q not in ("materials", "meshes", "audit")] + (["atlas " + a for a in WANT_ATLAS if a not in TRIABLE] if "materials" in STEPS else [])
        if bad:
            raise RuntimeError("a trial would write into the live folder: %s. Use VG_STEPS=materials,meshes VG_ATLAS=<%s>" % (bad, "|".join(TRIABLE)))
    elif set(STEPS) != {"audit"} and not may_write(HOME + "/x"):
        raise RuntimeError("install_window.txt does not name vel-guns: nothing is written into the live folder")


def save(asset):
    if not may_write(asset.get_path_name()):
        FAILS.append("refused to write " + asset.get_path_name())
        return
    for _ in range(12):                                                                       # another editor may be reading the file: try for two minutes
        if EAL.save_loaded_asset(asset, False):
            return
        unreal.log_warning("VELGUNS waiting for the file of " + asset.get_name())
        time.sleep(10)
    FAILS.append("save " + asset.get_name())


def instance(name, parent, folder=MATS):
    path = folder + "/" + name
    mi = load(path) if EAL.does_asset_exist(path) else AT.create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, load(parent))
    return mi


def home(folder, atlas):
    """In a trial the textures and the material of an atlas stay in the trial folder."""
    return HOME + "/Trial" if TRIAL and atlas in TRIABLE else folder


def materials():
    C = unreal.TextureCompressionSettings
    for atlas in WANT_ATLAS:
        for suffix in ("BC", "N", "ORM"):
            name = "T_VEL_GUN_%s_%s" % (atlas, suffix)
            task = unreal.AssetImportTask()
            task.filename, task.destination_path, task.destination_name = SRC + "tex/" + name + ".png", home(TEXS, atlas), name
            task.automated, task.replace_existing, task.save = True, True, False
            AT.import_asset_tasks([task])
            tex = load(home(TEXS, atlas) + "/" + name)
            tex.set_editor_property("compression_settings", {"BC": C.TC_BC7, "N": C.TC_NORMALMAP, "ORM": C.TC_MASKS}[suffix])
            tex.set_editor_property("srgb", suffix == "BC")
            tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if suffix == "N" else unreal.TextureGroup.TEXTUREGROUP_WORLD)
            if suffix == "N":
                tex.set_editor_property("flip_green_channel", False)
            save(tex)
    load(MASTER + WH.SUFFIX)                                                                 # must exist: this script never builds in the Paris folder
    place = load(PLACEHOLDER)
    for atlas in WANT_ATLAS:
        mis = [instance("MI_VEL_GUN_" + atlas, MASTER, home(MATS, atlas))]
        if atlas in ("Bunker", "Tower"):
            set_maps(mis[0], atlas)
            save(mis[0])
            mis.append(WH.make_holes_instance(MATS + "/MI_VEL_GUN_" + atlas, MATS, place, grid_axis=None, two_sided=True, name="MI_VEL_GUN_%s_WallHoles" % atlas))
        for mi in mis:
            set_maps(mi, atlas)
            save(mi)
            got = MEL.get_material_instance_texture_parameter_value(mi, "N")
            if got != load(home(TEXS, atlas) + "/T_VEL_GUN_%s_N" % atlas):
                FAILS.append("maps " + mi.get_name())
            s = MEL.get_statistics(mi)
            log("MI %s parent %s ps=%d smp=%d" % (mi.get_name(), mi.get_editor_property("parent").get_name(), s.num_pixel_shader_instructions, s.num_pixel_texture_samples))


def soft_materials():
    """Earth: the project's trench bank with more fresh soil, or the banks and ruts vanish at night. Net: the Works maps, seen from both sides."""
    mi = instance("MI_VEL_GUN_Bank", BANK)
    for key, value in dict(FreshStrength=1.0, FreshSoilAmount=0.75).items():
        MEL.set_material_instance_scalar_parameter_value(mi, key, value)
    MEL.set_material_instance_vector_parameter_value(mi, "FreshSoilColor", unreal.LinearColor(0.150, 0.098, 0.060, 1.0))
    MEL.update_material_instance(mi)
    save(mi)
    mi = instance("MI_VEL_GUN_Net", MASTER)
    over = mi.get_editor_property("base_property_overrides")
    over.set_editor_property("override_two_sided", True)
    over.set_editor_property("two_sided", True)
    mi.set_editor_property("base_property_overrides", over)
    set_maps(mi, "Works")
    save(mi)
    log("SOFT two sided %s fresh %s" % (mi.get_editor_property("base_property_overrides").get_editor_property("two_sided"),
                                        MEL.get_material_instance_scalar_parameter_value(load(MATS + "/MI_VEL_GUN_Bank"), "FreshSoilAmount")))


def earth_material():
    """M_VEL_GUN_Earth: turned earth round the duds. Colour, relief and roughness are the soil of the map's own ground (T_VEL_Field), laid from above in world space; the edge takes colour
    and normal of the ground below it from RVT_Environment. Vertex red = earth, green = foot, blue = dark to light."""
    sys.path.append("D:/UE5Projects/RTS_Survival/Source/Docs/Landscape")
    import ls_graph as g
    name, P, T = "M_VEL_GUN_Earth", unreal.MaterialProperty, unreal.MaterialSamplerType
    if not EAL.does_asset_exist(MATS + "/" + name):
        AT.create_asset(name, MATS, unreal.Material, unreal.MaterialFactoryNew())
    m = load(MATS + "/" + name)
    for _ in range(20):
        old = g.live_expressions(m)
        if not old:
            break
        for e in old:
            MEL.delete_material_expression(m, e)
        unreal.SystemLibrary.collect_garbage()
    g.failures.clear()
    g.begin(m, desc="Earth", group="Earth")
    rvt = g.N("RuntimeVirtualTextureSample", -1400, -300, virtual_texture=load("/Game/RTS_Survival/Meshes/RVTs/RVT_Environment"), material_type=unreal.RuntimeVirtualTextureMaterialType.BASE_COLOR_NORMAL_SPECULAR)
    lum = g.N("DotProduct", -1100, -420)
    g.C(rvt, "BaseColor", lum, "A")
    g.C(g.N("Constant3Vector", -1250, -360, constant=unreal.LinearColor(1, 1, 1, 1)), "", lum, "B")
    has = g.sat(g.mulc(lum, "", 400.0, -950, -420), "", -820, -420)
    ground = g.lerp(g.V("FallbackColor", unreal.LinearColor(0.075, 0.055, 0.038, 1), -1100, -220), "", rvt, "BaseColor", has, "", -650, -300)
    uv = g.op("Divide", g.mask(g.N("WorldPosition", -1700, 200), "", "RG", -1550, 200), "", g.S("TileCm", 430.0, -1550, 300), "", -1400, 200)
    tex = {}
    for k, y in (("D", 0), ("M", 260)):
        t = load(SOIL + k)
        masks = t.get_editor_property("compression_settings") == unreal.TextureCompressionSettings.TC_MASKS
        kind = T.SAMPLERTYPE_COLOR if t.get_editor_property("srgb") else T.SAMPLERTYPE_MASKS if masks else T.SAMPLERTYPE_LINEAR_COLOR
        tex[k] = g.N("TextureSample", -1200, y, texture=t, sampler_type=kind)
        g.C(uv, "", tex[k], "UVs")
    vc = g.N("VertexColor", -1200, 560)
    lit = g.lerp(g.S("Dark", 0.32, -900, 640), "", g.S("Light", 1.70, -900, 720), "", vc, "B", -700, 660)
    soil = g.mul(tex["D"], "RGB", lit, "", -650, 0)
    # the edge follows the clods of the soil: high ones stay earth longest
    ragged = g.addc(g.mulc(tex["M"], "B", 0.8, -900, 300), "", -0.4, -780, 300)
    earth = g.sat(g.op("Add", vc, "R", g.mul(ragged, "", g.op("Multiply", vc, "R", g.N("OneMinus", -900, 480), "", -780, 440), "", -640, 380), "", -520, 420), "", -400, 420)
    one = [e for e in g.live_expressions(m) if isinstance(e, unreal.MaterialExpressionOneMinus)][0]
    g.C(vc, "R", one, "")
    MEL.connect_material_property(g.lerp(ground, "", soil, "", earth, "", -250, -100), "", P.MP_BASE_COLOR)
    MEL.connect_material_property(g.lerp(g.const(0.92, -500, 760), "", tex["M"], "A", earth, "", -250, 700), "", P.MP_ROUGHNESS)
    MEL.connect_material_property(g.S("Specular", 0.25, -250, 820), "", P.MP_SPECULAR)
    # relief: x and y of the DirectX normal are world x and y, because the picture lies along them
    xy = g.addc(g.mulc(g.mask(tex["M"], "", "RG", -1000, 900) if False else g.op("AppendVector", tex["M"], "R", tex["M"], "G", -1000, 900), "", 2.0, -880, 900), "", -1.0, -760, 900)
    xy = g.mul(g.mul(xy, "", g.S("Relief", 1.5, -760, 1000), "", -640, 900), "", earth, "", -520, 900)
    side = g.N("AppendVector", -400, 900)
    g.C(xy, "", side, "A")
    g.C(g.const(0.0, -520, 1000), "", side, "B")
    bent = g.op("Add", g.N("VertexNormalWS", -520, 820), "", side, "", -280, 880)
    foot = g.mul(vc, "G", has, "", -400, 1080)
    normal = g.N("Normalize", -60, 900)
    g.C(g.lerp(bent, "", rvt, "Normal", foot, "", -170, 900), "", normal, "")
    m.set_editor_property("tangent_space_normal", False)
    MEL.connect_material_property(normal, "", P.MP_NORMAL)
    MEL.recompile_material(m)
    save(m)
    s = MEL.get_statistics(m)
    log("EARTH failures %s ps=%d smp=%d" % (g.failures, s.num_pixel_shader_instructions, s.num_pixel_texture_samples))
    if g.failures:
        FAILS.append("earth material")


def set_maps(mi, atlas):
    for key in ("BC", "N", "ORM"):
        MEL.set_material_instance_texture_parameter_value(mi, key, load(home(TEXS, atlas) + "/T_VEL_GUN_%s_%s" % (atlas, key)))
    MEL.set_material_instance_scalar_parameter_value(mi, "GlassGlow", GLOW)
    MEL.set_material_instance_vector_parameter_value(mi, "GlassColor", unreal.LinearColor(1.0, 0.56, 0.22, 1.0))
    MEL.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    MEL.update_material_instance(mi)


def slot_material(slot):
    if slot.endswith("_Bank"):
        return load(MATS + "/MI_VEL_GUN_Bank")
    if slot.endswith("_Earth"):
        return load(MATS + "/M_VEL_GUN_Earth")
    if slot.endswith("_Net"):
        return load(MATS + "/MI_VEL_GUN_Net")
    return load(home(MATS, slot.rsplit("_", 1)[1]) + "/MI_" + slot[2:])


def wanted(name):
    return not ONLY or any(name.startswith(o) for o in ONLY)


def sections(sms, mesh, lod=0):
    """[(slot index, triangles, collision)] per section."""
    return [(sms.get_lod_material_slot(mesh, lod, i), len(unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, lod, i)[1]) // 3, sms.is_section_collision_enabled(mesh, lod, i))
            for i in range(mesh.get_num_sections(lod))]


def fit_slots(sms, mesh, name):
    """A reimport over an older mesh keeps its slot names and materials. What a section really is, its triangle count says: name and material follow that. Returns the names by slot."""
    want, rows, mats = dict(IN_FBX[PRE + name]), sections(sms, mesh), list(mesh.get_editor_property("static_materials"))
    was = [(str(m.get_editor_property("material_slot_name")), str(m.get_editor_property("imported_material_slot_name"))) for m in mats]
    if len(rows) != len(want) or len({r[0] for r in rows}) != len(rows):
        FAILS.append("sections %s: %s, in the FBX %s" % (name, rows, want))
        return [w[0] for w in was]
    names = ["Unused_%d" % i for i in range(len(mats))]
    for index, tris, _hit in sorted(rows, key=lambda r: -r[1]):
        best = min(want, key=lambda k: abs(want[k] - tris))
        if len(rows) > 1 and abs(want.pop(best) - tris) > 0.02 * tris + 2:
            FAILS.append("section of %s with %d triangles is none of the FBX" % (name, tris))
        names[index] = best
    for m, slot in zip(mats, names):
        m.set_editor_property("material_slot_name", slot)
        m.set_editor_property("material_interface", slot_material(slot))
    while names and names[-1].startswith("Unused_"):
        names.pop()
        mats.pop()
    mesh.set_editor_property("static_materials", mats)
    if [w[0] for w in was] != names:
        log("SLOTS %s kept old ones (name, imported) %s, now %s" % (name, was, names))
    return names


def net_collision(sms, mesh, slots):
    """Nets stop no shot and no click, everything else does. A section's number is not its slot's number."""
    for lod in range(mesh.get_num_lods()):
        for i in range(mesh.get_num_sections(lod)):
            sms.enable_section_collision(mesh, not slots[sms.get_lod_material_slot(mesh, lod, i)].endswith("_Net"), lod, i)


def nets():
    """Only the collision per section of the live meshes in VG_ONLY, no import."""
    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    for name in [n for n in KIT["meshes"] if ONLY and wanted(n)]:
        mesh = load(MESHES + "/" + PRE + name)
        net_collision(sms, mesh, [str(m.get_editor_property("material_slot_name")) for m in mesh.get_editor_property("static_materials")])
        bad = check_slots(sms, mesh, name)
        log("NETS %s %s" % (name, bad or "right"))
        if bad:
            FAILS.append("nets " + name)
            continue
        mesh.modify()
        save(mesh)


def check_slots(sms, mesh, name):
    """Compares every section of every LOD with the material that is meant. Returns the faults."""
    want, bad = IN_FBX[PRE + name], []
    mats = mesh.get_editor_property("static_materials")
    names = [str(m.get_editor_property("material_slot_name")) for m in mats]
    for i, m in enumerate(mats):
        mat = m.get_editor_property("material_interface")
        if names[i] not in want:
            bad.append("slot %d is %s" % (i, names[i]))
        elif mat != slot_material(names[i]):
            bad.append("slot %s has %s" % (names[i], mat and mat.get_name()))
    for lod in range(mesh.get_num_lods()):
        rows = sections(sms, mesh, lod)
        for index, tris, hit in rows:
            slot = names[index]
            if lod == 0 and len(want) > 1 and abs(want.get(slot, 0) - tris) > 0.02 * tris + 2:
                bad.append("section with %d triangles shows %s (%s)" % (tris, slot, want))
            if hit == slot.endswith("_Net"):
                bad.append("LOD %d section %s collision %s" % (lod, slot, hit))
    return bad


def audit():
    """Read only: all live meshes against the FBX files."""
    sms, faults = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem), 0
    names = [n for n in KIT["meshes"] if wanted(n)]
    for name in names:
        bad = check_slots(sms, load(MESHES + "/" + PRE + name), name)
        faults += bool(bad)
        if bad:
            log("AUDIT %s %s" % (name, bad))
    log("AUDIT %d meshes, %d with a fault" % (len(names), faults))


def meshes():
    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    names = [n for n in KIT["meshes"] if wanted(n)]
    if os.environ.get("VG_TRIAL"):                                                            # import over a copy of the live mesh, as the installation does
        for name in names:
            if not EAL.does_asset_exist(MESHES + "/" + PRE + name) and EAL.does_asset_exist(HOME + "/Meshes/" + PRE + name):
                EAL.duplicate_asset(HOME + "/Meshes/" + PRE + name, MESHES + "/" + PRE + name)
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    for name in names:
        ui = unreal.FbxImportUI()
        for key, value in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False,
                               mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
            ui.set_editor_property(key, value)
        data = ui.get_editor_property("static_mesh_import_data")
        for key, value in dict(auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False, vertex_color_import_option=unreal.VertexColorImportOption.REPLACE,
                               combine_meshes=True, remove_degenerates=False, normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
            data.set_editor_property(key, value)
        task = unreal.AssetImportTask()
        task.filename, task.destination_path, task.destination_name = SRC + "fbx/" + PRE + name + ".fbx", MESHES, PRE + name
        task.automated, task.save, task.replace_existing, task.options = True, False, True, ui
        AT.import_asset_tasks([task])
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    for name in names:
        info, mesh = KIT["meshes"][name], load(MESHES + "/" + PRE + name)
        slots = fit_slots(sms, mesh, name)
        nanite = mesh.get_editor_property("nanite_settings")
        nanite.set_editor_property("enabled", False)
        mesh.set_editor_property("nanite_settings", nanite)
        if info["tris"] > 1500:
            o = unreal.EditorScriptingMeshReductionOptions()
            o.set_editor_property("auto_compute_lod_screen_size", False)
            big = name.endswith("_Base")
            rows = [(0.6 if big else 1.0, 1.0), (0.30, 0.45 if big else 0.22), (0.10, 0.16 if big else 0.08)]
            o.set_editor_property("reduction_settings", [unreal.EditorScriptingMeshReductionSettings(*q) for q in rows])
            sms.set_lods(mesh, o)
        net_collision(sms, mesh, slots)
        for key, at in KIT["sockets"].get(name, {}).items():
            sock = mesh.find_socket(key)
            if sock is None:
                sock = unreal.new_object(unreal.StaticMeshSocket, outer=mesh)
                sock.set_editor_property("socket_name", key)
                mesh.add_socket(sock)
            sock.set_editor_property("relative_location", unreal.Vector(*[v * 100 for v in at]))
        bad = check_slots(sms, mesh, name)
        if bad:                                                                               # not saved: the old file stays
            FAILS.append("slots of %s: %s" % (name, bad))
            continue
        mesh.modify()
        save(mesh)
        b, (lo, hi) = mesh.get_bounding_box(), info["bounds"]
        err = max(abs(a - c) for a, c in zip((b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z), lo + hi))
        body = mesh.get_editor_property("body_setup")
        hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0
        tris = [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())]
        log("MESH %-22s tris %s slots %s hulls %d/%d err %.1f sockets %d" % (name, tris, slots, hulls, info["hulls"], err, len(KIT["sockets"].get(name, {}))))
        if err > (12 if any(q.endswith("_Net") for q in slots) else 3) or hulls != info["hulls"] or not sms.has_vertex_colors(mesh) or sorted(slots) != sorted(info["slots"]):
            FAILS.append("mesh " + name)


# ------------------------------------------------------------------ Blueprints
def native(name):
    cls = unreal.load_class(None, "/Script/RTS_Survival." + name)
    if cls is None:
        raise RuntimeError("C++ class missing in this DLL: " + name)
    return cls


def blueprint(name, parent):
    path = HOME + "/" + name
    if EAL.does_asset_exist(path):
        return load(path)
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", parent)
    return AT.create_asset(name, HOME, unreal.Blueprint, factory)


def mesh_of(name):
    return load(MESHES + "/" + PRE + name)


def nav_blocks(boxes):
    out = []
    for cx, cy, z0, z1, hx, hy, yaw in boxes:
        b = unreal.WarsawNavBlock()
        b.set_editor_property("center", unreal.Vector(cx * 100, cy * 100, (z0 + z1) * 50))
        b.set_editor_property("half_size", unreal.Vector(hx * 100, hy * 100, (z1 - z0) * 50))
        b.set_editor_property("yaw", yaw)
        out.append(b)
    return out


def templates(bp):
    named = cb._named(bp)
    return {n: cb._own(bp, named, n) for n in named if not n.startswith("__")}


def finish(bp, note):
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    log("BP %s %s" % (bp.get_name(), note))


def lamp(comp, at, candela=None, reach=None):
    comp.set_editor_property("relative_location", unreal.Vector(*[v * 100 for v in at]))
    if candela:
        comp.set_editor_property("intensity", candela)
    if reach:
        comp.set_editor_property("attenuation_radius", reach)


def posts():
    for name, body, prefix, atlas, door, room in (("BP_VEL_ControlBunker", "BunkerBody", "Bunker", "Bunker", "Lamp", "Panel"), ("BP_VEL_ObservationPost", "PostTower", "Post", "Tower", "Lamp", "Cabin")):
        if not wanted(name):
            continue
        bp = blueprint(name, native("VelbertCapturePost"))
        named = cb._named(bp)
        if "WallHoleDamage" not in named:
            cb._add_component(bp, named["__actor__"][0], unreal.WallHoleDamageComponent, "WallHoleDamage")
        own = templates(bp)
        for comp, part in (("BodyMesh", body), ("BanksMesh", prefix + "Banks"), ("ShieldMesh", prefix + "Shield"), ("OursMesh", prefix + "Ours")):
            own[comp].set_editor_property("static_mesh", mesh_of(part))
        rb.setup_holes_template(own["WallHoleDamage"], "core", False, rb.debris_meshes(), True, "E2_Citadel")
        own["WallHoleDamage"].set_editor_property("WallMeshComponentName", "BodyMesh")
        own["WallHoleDamage"].set_editor_property("DamagedMaterials", [load(MATS + "/MI_VEL_GUN_%s_WallHoles" % atlas)])
        hole = own["WallHoleDamage"].get_editor_property("HoleSettings")
        hole.set_editor_property("max_hole_radius", 85.0 if atlas == "Bunker" else 45.0)
        own["WallHoleDamage"].set_editor_property("HoleSettings", hole)
        socks = KIT["sockets"][body]
        lamp(own["DoorLamp"], socks[door], 18.0, 850.0)
        lamp(own["RoomLamp"], (socks[room][0], socks[room][1], socks[room][2] + 0.7) if room == "Panel" else socks[room], 14.0, 650.0)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        cdo = unreal.get_default_object(bp.generated_class())
        cdo.set_editor_property("nav_blocks", nav_blocks(KIT["meshes"][body]["nav"]))
        if name == "BP_VEL_ObservationPost":                                                 # 12 s, the class default is 15 s
            s = cdo.get_editor_property("capture_settings")
            if not s.import_text("(AmountCaptureUnitsNeeded=2,CaptureDuration=12.0,CaptureProgressBarScale=1.0)"):
                raise RuntimeError("capture settings refused")
            cdo.set_editor_property("capture_settings", s)
        finish(bp, "nav %d" % len(KIT["meshes"][body]["nav"]))


def places():
    pads = json.load(open(SRC + "pads.json"))["places"]
    for n in ("1", "2", "3"):
        name = "BP_VEL_GunPlace_" + n
        if not wanted(name):
            continue
        bp = blueprint(name, native("VelbertGunPlace"))
        own = templates(bp)
        for part in ("Base", "Banks", "Sound", "Empty", "InUse", "Destroyed"):
            own[part + "Mesh"].set_editor_property("static_mesh", mesh_of("Place%s_%s" % (n, part)))
        lamps = KIT["lamps"][n]
        lamp(own["TableLamp"], lamps[0], 14.0, 800.0)
        lamp(own["StoreLamp"], lamps[1], 14.0, 800.0)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        cdo = unreal.get_default_object(bp.generated_class())
        cdo.set_editor_property("nav_blocks", nav_blocks(KIT["place_nav"][n]))
        row = pads["VEL_GunPlace_" + n]
        cdo.set_editor_property("pads_in_place_space", [unreal.Transform(unreal.Vector(p["at"][0] - row["actor_at"][0], p["at"][1] - row["actor_at"][1], 0), unreal.Rotator(roll=0, pitch=0, yaw=p["yaw"]), unreal.Vector(1, 1, 1))
                                                        for p in row["pads"]])
        finish(bp, "nav %d pads %d" % (len(KIT["place_nav"][n]), len(row["pads"])))


# single things: Blueprint -> parts (mesh, place in m, yaw), blocks: stops shots and stands in the way
def props_table():
    one = lambda mesh, blocks: ([(mesh, (0, 0, 0), 0)], blocks)  # noqa: E731
    t = {"Locator": ([("LocatorBase", (0, 0, 0), 0), ("LocatorHorns", KIT["sockets"]["LocatorBase"]["Turn"], 0)], True),
         "Searchlight": ([("SearchlightBase", (0, 0, 0), 0), ("SearchlightYoke", KIT["sockets"]["SearchlightBase"]["Turn"], 0),
                          ("SearchlightHead", KIT["sockets"]["SearchlightYoke"]["Pitch"], 0)], True),                # hangs on the yoke, so that a turn of the yoke takes it along
         "GeneratorTruck": one("GeneratorTruck", True)}
    for n in ("ShellStack", "CrateStack", "TarpStack0", "TarpStack1", "Barrels", "CaseRack", "BagWall1"):
        t[n] = one(n, True)
    for n in ("CrateOpen", "CaseHeap", "Lantern", "CableDuct", "CableGround", "WirePole0", "WirePole1", "WireSpan", "SignBattery", "SignAmmo", "SignShield", "SignPlace", "SignDuds",
              "SignLightsOut", "SignWeight", "WarnStakes", "Grave_Dud500", "Grave_Dud1000", "Grave_DudCookie", "Grave_DudSticks", "Grave_Opened"):
        t[n] = one(n, False)
    return t


def props():
    parent = native("EnvironmentActor")
    for short, (parts, blocks) in props_table().items():
        name = "BP_VEL_GUN_" + short
        if not wanted(name):
            continue
        bp = blueprint(name, parent)
        named = cb._named(bp)
        root = next((named[n][0] for n in ("DefaultSceneRoot", "RootComponent", "__root__") if n in named), named["__actor__"][0])
        navs = [b for mesh, _at, _y in parts for b in KIT["meshes"][mesh]["nav"]] if blocks else []
        want = [p[0] for p in parts] + ["NavBlock_%02d" % i for i in range(len(navs))]
        for w in want:
            if w not in named:
                cb._add_component(bp, cb._named(bp)["SearchlightYoke"][0] if w == "SearchlightHead" else root, unreal.BoxComponent if w.startswith("NavBlock_") else unreal.StaticMeshComponent, w)
        own = templates(bp)
        for mesh, at, yaw in parts:
            c = own[mesh]
            if blocks:
                rb.setup_mesh_template(c, mesh_of(mesh))
            else:
                c.set_editor_property("static_mesh", mesh_of(mesh))
                c.set_editor_property("can_ever_affect_navigation", False)
                c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
                c.set_editor_property("cast_shadow", mesh not in ("WireSpan", "CableGround"))
            c.set_editor_property("receives_decals", False)
            c.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE if mesh in ("LocatorHorns", "SearchlightYoke", "SearchlightHead") else unreal.ComponentMobility.STATIC)
            c.set_editor_property("relative_location", unreal.Vector(*[v * 100 for v in at]))
            c.set_editor_property("relative_rotation", unreal.Rotator(roll=0, pitch=0, yaw=yaw))
        for i, (cx, cy, z0, z1, hx, hy, yaw) in enumerate(navs):
            box = own["NavBlock_%02d" % i]
            rb.setup_nav_box(box, [v * 100 for v in (cx - hx, cy - hy, z0, cx + hx, cy + hy, z1)])
            box.set_editor_property("relative_rotation", unreal.Rotator(roll=0, pitch=0, yaw=yaw))
        finish(bp, "parts %d nav %d" % (len(parts), len(navs)))


try:
    guard()
    for step in STEPS:
        if step == "blueprints":
            posts()
            places()
            props()
        else:
            {"earth": earth_material, "materials": materials, "soft": soft_materials, "meshes": meshes, "audit": audit, "nets": nets, "props": props, "places": places, "posts": posts}[step]()
except Exception:
    FAILS.append("exception")
    unreal.log_error("VELGUNS " + traceback.format_exc())
log("RESULT " + ("OK" if not FAILS else "FAIL %s" % FAILS))
