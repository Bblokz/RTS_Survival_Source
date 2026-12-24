"""Kursk steppe plants: atlas, material instance, meshes, foliage types and the crushable patch Blueprints.

    python ku_cmd.py Kursk/Vegetation/ku_veg_import.py          (inside the throwaway editor; re-runnable)

Source: D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Kursk/Vegetation (build_veg_cells.py, compose_veg_atlas.py,
build_veg_meshes.py). ONE 2048 atlas with 16 slots and ONE material instance for every plant, standing, crushed or foliage.
An existing mesh is kept unless its name is in REPLACE (a reimport over a mesh once saved empty LODs): then it is deleted first.
"""
import json

import unreal

SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Kursk/Vegetation/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Kursk/Vegetation"
MASTER = "/Game/RTS_Survival/Blueprints/Environment/GroundFoliage/Materials/M_GroundFoliage"
CROPS = "/Game/RTS_Survival/Blueprints/Environment/CrushableInstancedActor/FarmCrops/"
CUES = "/Game/RTS_Survival/Sounds/Environment/KurskCrush/Cue_KU_Crush_"
SETTINGS = "/Game/RTS_Survival/Sounds/Settings/Collapse/"
EAL, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
REPLACE = set()
SCALARS = {"RootOcclusion": 0.30, "Roughness": 0.92, "Specular": 0.12, "WindSpeed": 1.0, "WindStrength": 7.0}
VECTORS = {"TintA": (1.12, 1.09, 1.01), "TintB": (1.48, 1.44, 1.33)}
# foliage: name -> (casts a shadow, fade start m, fade end m). The camera reaches 48 m up, the far screen edge about 100 m
SHADOW = {"Dock_A", "Hogweed_A", "Wormwood_Young", "FeatherGrass_Drift", "FeatherGrass_DriftB", "FeatherGrass_DriftC", "FeatherGrass_A"}     # not the reeds: dark blocks with long shadows read as soldiers
# Blueprint: variants [(mesh, weight)], crushed mesh, cue, debris from (Wheat soft / Vineyard woody), layout
L = lambda row, plant, jit, miss, lo, hi, yaw=True, inset=25.0: dict(row_spacing=row, plant_spacing=plant, position_jitter=jit, missing_plant_chance=miss, min_scale=lo, max_scale=hi, random_yaw=yaw, edge_inset=inset, random_seed=4100)  # noqa: E731
PATCHES = {
    "Sunflowers": ([("Sunflower_A", 1.0), ("Sunflower_B", 0.45)], "Sunflower", "Stalks", "Vineyard", L(125, 85, 0.14, 0.16, 0.85, 1.15)),
    "Reeds": ([("Reed_A", 1.0), ("Reed_B", 0.8)], "Reed", "Reeds", "Wheat", L(100, 105, 0.42, 0.10, 0.75, 1.12, inset=0.0)),
    "ThistleThicket": ([("Thistle_A", 1.0)], "Thistle", "Stalks", "Wheat", L(125, 125, 0.48, 0.22, 0.85, 1.25)),
    "Blackthorn": ([("Blackthorn_A", 1.0)], "Blackthorn", "Twigs", "Vineyard", L(175, 170, 0.42, 0.12, 0.75, 1.2, inset=40.0)),
    "Tumbleweed": ([("Tumbleweed_A", 1.0)], "Tumbleweed", "Tumbleweed", "Wheat", L(195, 185, 0.5, 0.30, 0.7, 1.25, inset=0.0)),
    "Burdock": ([("Burdock_A", 1.0)], "Burdock", "Leaves", "Wheat", L(135, 135, 0.45, 0.12, 0.8, 1.2)),
    "Wormwood": ([("Wormwood_A", 1.0)], "Wormwood", "DryGrass", "Wheat", L(130, 130, 0.48, 0.24, 0.8, 1.2)),
    "TallGrass": ([("TallGrass_A", 1.0)], "TallGrass", "DryGrass", "Wheat", L(125, 120, 0.5, 0.12, 0.85, 1.25)),
}
OUT = dict(errors=[])


def save(obj):
    if not unreal.EditorLoadingAndSavingUtils.save_packages([obj.get_outermost()], False):
        OUT["errors"].append("save failed " + obj.get_path_name())


def run_import(path, folder, name, options=None):
    t = unreal.AssetImportTask()
    for k, v in dict(filename=path, destination_path=folder, destination_name=name, automated=True, replace_existing=True, save=False).items():
        t.set_editor_property(k, v)
    if options:
        t.options = options
    TOOLS.import_asset_tasks([t])
    return unreal.load_asset(folder + "/" + name)


def textures():
    c = unreal.TextureCompressionSettings
    out = []
    for name, srgb, comp in (("T_KU_Vegetation_BC", True, c.TC_DEFAULT), ("T_KU_Vegetation_N", False, c.TC_NORMALMAP)):
        t = run_import(SRC + "Textures/" + name + ".png", HOME + "/Textures", name)
        t.set_editor_property("srgb", srgb)
        t.set_editor_property("compression_settings", comp)
        t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
        t.set_editor_property("never_stream", True)                           # one atlas for every plant, always in view; streamed, it stayed a blur
        if srgb:                                                              # keeps thin blades alive in the small mips
            t.set_editor_property("do_scale_mips_for_alpha_coverage", True)
            t.set_editor_property("alpha_coverage_thresholds", unreal.Vector4(0, 0, 0, 0.5))
        else:
            t.set_editor_property("flip_green_channel", True)                  # Blender writes OpenGL normals
        save(t)
        OUT[name] = [t.blueprint_get_size_x(), t.blueprint_get_size_y()]
        out.append(t)
    return out


def material(bc, nm):
    path = HOME + "/Materials/MI_KU_Vegetation"
    mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset("MI_KU_Vegetation", HOME + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, unreal.load_asset(MASTER))
    MEL.set_material_instance_texture_parameter_value(mi, "Atlas", bc)
    MEL.set_material_instance_texture_parameter_value(mi, "AtlasNormal", nm)
    have = {str(n) for n in MEL.get_scalar_parameter_names(mi)}
    for k, v in SCALARS.items():
        if k not in have:
            OUT["errors"].append("no scalar %s, the material has %s" % (k, sorted(have)))
        MEL.set_material_instance_scalar_parameter_value(mi, k, v)
    for k, v in VECTORS.items():
        MEL.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(v[0], v[1], v[2], 1.0))
    MEL.update_material_instance(mi)
    save(mi)
    OUT["material"] = {k: round(MEL.get_material_instance_scalar_parameter_value(mi, k), 3) for k in SCALARS}
    return mi


def options():
    ui = unreal.FbxImportUI()
    for k, v in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False, automated_import_should_detect_type=False,
                     mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
        ui.set_editor_property(k, v)
    d = ui.get_editor_property("static_mesh_import_data")
    for k, v in dict(combine_meshes=True, auto_generate_collision=False, generate_lightmap_u_vs=False, build_nanite=False, remove_degenerates=True,
                     vertex_color_import_option=unreal.VertexColorImportOption.REPLACE, normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
        d.set_editor_property(k, v)
    return ui


def meshes(mi):
    info = json.load(open(SRC + "meshes.json"))
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX False")
    try:
        for name, rec in info.items():
            n = "SM_KUV_" + name
            path = HOME + "/Meshes/" + n
            if EAL.does_asset_exist(path) and name in REPLACE:
                EAL.delete_asset(path)
            if EAL.does_asset_exist(path):
                m = unreal.load_asset(path)
            else:
                m = run_import(SRC + "FBX/" + n + ".fbx", HOME + "/Meshes", n, options())
                if not isinstance(m, unreal.StaticMesh):
                    OUT["errors"].append("import failed " + n)
                    continue
                ns = m.get_editor_property("nanite_settings")
                ns.set_editor_property("enabled", False)
                m.set_editor_property("nanite_settings", ns)
                bs = SMS.get_lod_build_settings(m, 0)
                bs.set_editor_property("recompute_normals", False)
                bs.set_editor_property("distance_field_resolution_scale", 0.0)
                SMS.set_lod_build_settings(m, 0, bs)
                SMS.remove_collisions(m)
            m.set_material(0, mi)
            save(m)
            b = m.get_bounding_box()
            err = max(abs(b.min.x - rec["min"][0]), abs(b.max.x - rec["max"][0]), abs(b.min.y + rec["max"][1]), abs(b.max.y + rec["min"][1]), abs(b.max.z - rec["max"][2]))
            tris = m.get_num_triangles(0)
            if err > 1.5 or tris != rec["tris"] or not SMS.has_vertex_colors(m):
                OUT["errors"].append("%s: bounds off by %.1f cm, %d of %d triangles, vertex colours %s" % (n, err, tris, rec["tris"], SMS.has_vertex_colors(m)))
    finally:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX True")
    OUT["meshes"] = len(info)
    return info


def foliage_types(info):
    done = 0
    for name, rec in info.items():
        if rec["role"] != "foliage":
            continue
        n = "FT_KUV_" + name
        path = HOME + "/FoliageTypes/" + n
        ft = unreal.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset(n, HOME + "/FoliageTypes", unreal.FoliageType_InstancedStaticMesh, unreal.FoliageType_InstancedStaticMeshFactory())
        ft.set_editor_property("mesh", unreal.load_asset(HOME + "/Meshes/SM_KUV_" + name))
        cast = name in SHADOW
        for k, v in dict(cast_shadow=cast, cast_dynamic_shadow=cast, cast_static_shadow=False, affect_distance_field_lighting=False, affect_dynamic_indirect_lighting=False,
                         receives_decals=False, enable_density_scaling=name not in SHADOW, cull_distance=unreal.Int32Interval(min=14000, max=19000)).items():
            try:
                ft.set_editor_property(k, v)
            except Exception as e:
                OUT["errors"].append("%s %s: %s" % (n, k, str(e)[:90]))
        body = ft.get_editor_property("body_instance")
        body.set_editor_property("collision_profile_name", "NoCollision")
        ft.set_editor_property("body_instance", body)
        save(ft)
        done += 1
    OUT["foliage types"] = done


def with_sound(fx, group):
    """The struct's fields are EditDefaultsOnly: only text gets in. The cue has no attenuation of its own, so it comes with these two."""
    import re
    text = fx.export_text()
    for field, path, cls in (("CollapseSfx", CUES + group, "/Script/Engine.SoundCue"), ("SfxAttenuation", SETTINGS + "Att_Collapse", "/Script/Engine.SoundAttenuation"),
                             ("SfxConcurrency", SETTINGS + "SC_Collapse", "/Script/Engine.SoundConcurrency")):
        value = "%s=\"%s'%s.%s'\"" % (field, cls, path, path.rsplit("/", 1)[1])
        text, n = re.subn(r'%s=(None|"[^"]*"|[^,()"]+)' % field, lambda _m: value, text)
        if n == 0:
            text = text.rstrip()[:-1] + "," + value + ")"
    fx.import_text(text)
    return fx


def parent_sound():
    return [str(unreal.get_default_object(unreal.load_object(None, "%sBP_CropField_%s.BP_CropField_%s_C" % (CROPS, d, d))).get_editor_property("crush_fx").export_text()) for d in ("Wheat", "Vineyard")]


PARENT = parent_sound()


def patches():
    missing = []
    for name, (variants, crushed, cue, debris, layout) in PATCHES.items():
        n = "BP_KU_Veg_" + name
        path = HOME + "/" + n
        if EAL.does_asset_exist(path):
            bp = unreal.load_asset(path)
        else:
            f = unreal.BlueprintFactory()
            f.set_editor_property("parent_class", unreal.load_object(None, CROPS + "BP_CropField_Wheat.BP_CropField_Wheat_C"))
            bp = TOOLS.create_asset(n, HOME, unreal.Blueprint, f)
            unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        cdo = unreal.get_default_object(bp.generated_class())
        vs = []
        for mesh, w in variants:
            v = unreal.CrushableCropVariant()
            v.set_editor_property("intact_mesh", unreal.load_asset(HOME + "/Meshes/SM_KUV_" + mesh))
            v.set_editor_property("crushed_mesh", unreal.load_asset(HOME + "/Meshes/SM_KUV_" + crushed + "_Crushed"))
            v.set_editor_property("weight", w)
            vs.append(v)
        cdo.set_editor_property("variants", vs)
        lay = unreal.CrushableCropLayout()
        for k, v in layout.items():
            lay.set_editor_property(k, v)
        cdo.set_editor_property("layout", lay)
        for k, v in dict(crush_destruction_type=unreal.CrushDestructionType.ANY_TANK, standing_plants_nav_area=None, material_override=None, standing_plants_cast_shadow=True, crushed_plants_cast_shadow=False).items():
            cdo.set_editor_property(k, v)
        fx = unreal.get_default_object(unreal.load_object(None, "%sBP_CropField_%s.BP_CropField_%s_C" % (CROPS, debris, debris))).get_editor_property("crush_fx").copy()     # a copy: the property itself is a live view of the wheat's own defaults
        if EAL.does_asset_exist(CUES + cue):
            fx = with_sound(fx, cue)
        else:
            missing.append(cue)
        cdo.set_editor_property("crush_fx", fx)
        if parent_sound() != PARENT:
            raise RuntimeError("the shared wheat Blueprint was changed in memory: quit without saving")
        got = cdo.get_editor_property("crush_fx").collapse_sfx
        sp = cdo.get_editor_property("field_outline")                           # a hand-placed one starts as a 5 x 4 m patch
        sp.clear_spline_points(False)
        for x, y in ((-250, -170), (250, -200), (270, 190), (-230, 200)):
            sp.add_spline_point(unreal.Vector(x, y, 0), unreal.SplineCoordinateSpace.LOCAL, False)
        for i in range(4):
            sp.set_spline_point_type(i, unreal.SplinePointType.LINEAR, False)
        sp.set_closed_loop(True, True)
        save(bp)
        OUT[n] = dict(sound=got.get_name() if got else None, plants=[v.intact_mesh.get_name() for v in cdo.get_editor_property("variants")])
    if missing:
        OUT["sounds not there yet"] = sorted(set(missing))


mi = material(*textures())
info = meshes(mi)
foliage_types(info)
patches()
print(json.dumps(OUT, indent=1))
