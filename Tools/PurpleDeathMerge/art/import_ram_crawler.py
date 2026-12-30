"""Lead-reviewed Unreal 5.5 Python import. Creates four new Ram packages only."""
import gzip
import json
import math
from pathlib import Path

import unreal as ue

HERE = Path(__file__).resolve().parent
UNIT = "/Game/RTS_Survival/Units/PurpleDeath"
ART = UNIT + "/Merge/Art"
MESH = "SM_PDMerge_RamCrawler"
MATERIALS = tuple("M_PDMerge_RamCrawler_" + kind for kind in ("Collar", "Glass", "Bone"))
DESTINATIONS = (*MATERIALS, MESH)
GLASS_TEMPLATE = ART + "/MI_PDMerge_SpecimenGlass"
GLASS_PARENT = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Tests/Glass/M_PDG_SpecimenGlass"
RAM_MESH = UNIT + "/Ram/SK_PD_Ram"
RAM_BONE = UNIT + "/Ram/MI_PD_Ram_Bone"
THREAD_COLOR = (.235, .008, .015)
THREAD_GLOW = .85
THREAD_THICKNESS = .064
EAL, MEL, MP = ue.EditorAssetLibrary, ue.MaterialEditingLibrary, ue.MaterialProperty


def require(condition, message):
    if not condition:
        raise RuntimeError("Ram Crawler import: " + message)
    return condition


def preflight():
    content = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_content_dir()))
    folder = content / ART.removeprefix("/Game/")
    conflicts = [name for name in DESTINATIONS if EAL.does_asset_exist(ART + "/" + name)
                 or any((folder / (name + suffix)).exists() for suffix in (".uasset", ".umap"))]
    require(not conflicts, f"existing destinations {conflicts}")


def load_geometry():
    with gzip.open(HERE / "ram_crawler_geometry.json.gz", "rt", encoding="utf-8") as file:
        data = json.load(file)
    require(data["format"] == 1 and data["bone"] == "body" and data["origin_cm"] == [0, 0, 72], "reference frame")
    require(data["slots"] == ["CollarAndFrame", "Glass", "Bone"], "slot contract")
    require(len(data["lods"]) == len(data["proof"]) == len(data["screen_sizes"]) == 3, "LOD payload")
    for lod, proof in zip(data["lods"], data["proof"]):
        require(len(lod["p"]) == len(lod["n"]) == len(lod["uv"]) == len(lod["c"]), "vertex buffers")
        for key, width in (("p", 3), ("n", 3), ("uv", 16), ("c", 4)):
            require(all(len(row) == width and all(math.isfinite(value) for value in row) for row in lod[key]), key)
        require(len(lod["t"]) == len(lod["s"]) == proof["triangles"][-1]
                and set(lod["s"]) == {0, 1, 2}, "triangle slots")
        require(all(len(set(row)) == 3 and all(isinstance(index, int) and 0 <= index < len(lod["p"])
                    for index in row) for row in lod["t"]), "triangle index")
        require([lod["s"].count(slot) for slot in range(3)] == proof["sections"], "section triangles")
    require(len(data["lods"][-1]["t"]) < 400, "far LOD cost")
    return data


def reference_bone(data):
    ram = require(ue.load_asset(RAM_MESH), RAM_MESH)
    bones = ue.SkeletonModifier()
    require(bones.set_skeletal_mesh(ram), "read the Ram reference skeleton")
    require(str(bones.get_parent_name("body")) == "root", "body parent")
    pose = bones.get_bone_transform("body", True)
    expected = ue.Vector(*data["origin_cm"])
    require((pose.translation - expected).length() < .01, f"body reference translation {pose.translation}")
    quat = pose.rotation
    require(max(abs(quat.x), abs(quat.y), abs(quat.z), abs(abs(quat.w) - 1)) < .0001, f"body rotation {quat}")
    require((pose.scale3d - ue.Vector(1, 1, 1)).length() < .0001, "body reference scale")


def native_materials():
    glass = require(ue.load_asset(GLASS_TEMPLATE), GLASS_TEMPLATE)
    parent = glass.get_editor_property("parent")
    require(isinstance(parent, ue.Material) and parent.get_path_name().split(".")[0] == GLASS_PARENT,
            "saved Merge glass has the specimen master")
    base = require(MEL.get_material_property_input_node(parent, MP.MP_BASE_COLOR), "specimen surface expression")
    require(isinstance(base, ue.MaterialExpressionCustom), "specimen shader is a Custom expression")
    code = base.get_editor_property("code")
    # Read the saved, approved parent. Refuse an incompatible graph instead of importing a substitute.
    require("FGlassThread" in code and "Glow = ThreadColor" in code and "normalize(LocalN)" in code, "specimen code")
    bore = require(ue.load_asset(RAM_BONE), RAM_BONE)
    bone_names = {str(name) for name in MEL.get_vector_parameter_names(bore)}
    require({"HornDark", "HornPale"} <= bone_names and "HornRough" in
            {str(name) for name in MEL.get_scalar_parameter_names(bore)}, "actual Ram bone palette")
    palette = [MEL.get_material_instance_vector_parameter_value(bore, key) for key in ("HornDark", "HornPale")]
    rough = MEL.get_material_instance_scalar_parameter_value(bore, "HornRough")
    require(0 < rough <= 1 and 0 < palette[0].r < palette[1].r, "Ram horn values")
    scalars = {}
    for name in ("ThreadTurns", "ThreadTilt", "Smoke", "Rough"):
        require(name in {str(n) for n in MEL.get_scalar_parameter_names(glass)}, f"specimen parameter {name}")
        scalars[name] = MEL.get_material_instance_scalar_parameter_value(glass, name)
    require("GlassTint" in {str(n) for n in MEL.get_vector_parameter_names(glass)}, "specimen tint parameter")
    tint = MEL.get_material_instance_vector_parameter_value(glass, "GlassTint")
    return code, palette, rough, scalars, tint


def node(mat, kind, x, y, **settings):
    expression = require(MEL.create_material_expression(mat, getattr(ue, "MaterialExpression" + kind), x, y),
                         "create " + kind)
    for name, value in settings.items():
        expression.set_editor_property(name, value)
    return expression


def connect(source, channel, target, pin=""):
    require(MEL.connect_material_expressions(source, channel, target, pin), f"wire {channel} to {pin}")


def output(source, pin, prop):
    require(MEL.connect_material_property(source, pin, prop), f"wire material {prop}")


def custom(mat, text, code, sources, x, y, outputs=()):
    pins = []
    for name, _, _ in sources:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    extra = []
    for name, output_type in outputs:
        item = ue.CustomOutput()
        item.set_editor_property("output_name", name)
        item.set_editor_property("output_type", output_type)
        extra.append(item)
    result = node(mat, "Custom", x, y, code=code, description=text, inputs=pins,
                  output_type=ue.CustomMaterialOutputType.CMOT_FLOAT3, additional_outputs=extra)
    for name, source, channel in sources:
        connect(source, channel, result, name)
    return result


def scalar(mat, name, value, x, y):
    return node(mat, "ScalarParameter", x, y, parameter_name=name, default_value=value)


def rgb(mat, name, value, x, y):
    return node(mat, "VectorParameter", x, y, parameter_name=name, default_value=value)


def transform(mat, source, from_space, to_space, x, y):
    expr = node(mat, "Transform", x, y,
                transform_source_type=getattr(ue.MaterialVectorCoordTransformSource, "TRANSFORMSOURCE_" + from_space),
                transform_type=getattr(ue.MaterialVectorCoordTransform, "TRANSFORM_" + to_space))
    connect(source, "", expr)
    return expr


GROW_CODE = """
float T = saturate(Growth) * 4.0;
if (T >= 4.0) return float3(0,0,0);
float A = smoothstep(0.0, 1.0, frac(T));
float3 K0 = float3(U0, U1.x), K1 = float3(U1.y, U2);
float3 K2 = float3(U3, U4.x), K3 = float3(U4.y, U5);
if (T < 1.0) return lerp(K0, K1, A);
if (T < 2.0) return lerp(K1, K2, A);
if (T < 3.0) return lerp(K2, K3, A);
return lerp(K3, float3(0,0,0), A);
"""


def growth(mat):
    value = scalar(mat, "GraftGrowth", 1.0, -900, 0)
    value.set_editor_property("slider_min", 0.0)
    value.set_editor_property("slider_max", 1.0)
    inputs = [("Growth", value, "")]
    inputs += [(f"U{i}", node(mat, "TextureCoordinate", -900, 110 + i * 95, coordinate_index=i), "")
               for i in range(6)]
    local = custom(mat, "Approved Ram keys in body-space cm", GROW_CODE, inputs, -620, 0)
    world = transform(mat, local, "LOCAL", "WORLD", -350, 0)
    # UE 5.5 Python's MaterialProperty enum omits WPO. Use the existing editor delegate.
    require(ue.NomadicDeployEditorLibrary.connect_world_position_offset(world, ""), "WPO delegate")


def matrix_code(matrix):
    rows = [f"dot(V, float3({', '.join(f'{value:.8f}' for value in row)}))" for row in matrix]
    return "return normalize(float3(" + ", ".join(rows) + "));"


def specimen(mat, data, code, scalars, tint):
    mat.set_editor_property("tangent_space_normal", False)
    uv6 = node(mat, "TextureCoordinate", -1550, -550, coordinate_index=6)
    uv7 = node(mat, "TextureCoordinate", -1550, -450, coordinate_index=7)
    local = custom(mat, "Unposed Crawler pane coordinates in cm", "return float3(XY, Z.x);",
                   [("XY", uv6, ""), ("Z", uv7, "")], -1300, -520)
    world_normal = node(mat, "VertexInterpolator", -1530, -300)
    connect(node(mat, "VertexNormalWS", -1760, -300), "", world_normal)
    local_normal = transform(mat, world_normal, "WORLD", "LOCAL", -1320, -330)
    camera = transform(mat, node(mat, "CameraVectorWS", -1550, -160), "WORLD", "LOCAL", -1320, -160)
    source_normal = custom(mat, "Body normal back to tilted donor pane", matrix_code(data["normal_to_donor"]),
                           [("V", local_normal, "")], -1120, -330)
    source_eye = custom(mat, "Body view back to tilted donor pane", matrix_code(data["direction_to_donor"]),
                        [("V", camera, "")], -1120, -150)
    inputs = [("Local", local, ""), ("ToCam", source_eye, ""), ("LocalN", source_normal, ""), ("WorldN", world_normal, "")]
    head = data["donor_head"]
    vectors = dict(HeadCentre=ue.LinearColor(*head["centre_cm"], 1), HeadRadii=ue.LinearColor(*head["radii_cm"], 1),
                   ThreadColor=ue.LinearColor(*THREAD_COLOR, 1), GlassTint=tint)
    for i, (name, value) in enumerate(vectors.items()):
        inputs.append((name, rgb(mat, name, value, -1100, -1150 - i * 120), ""))
    for i, (name, value) in enumerate(dict(scalars, ThreadGlow=THREAD_GLOW, ThreadThickness=THREAD_THICKNESS).items()):
        inputs.append((name, scalar(mat, name, value, -830, -1150 - i * 95), ""))
    types = ue.CustomMaterialOutputType
    surface = custom(mat, "Saved specimen glass and red thread", code, inputs, -570, -650,
                     (("Normal", types.CMOT_FLOAT3), ("Glow", types.CMOT_FLOAT3),
                      ("Roughness", types.CMOT_FLOAT1), ("Spec", types.CMOT_FLOAT1)))
    for pin, prop in (("", MP.MP_BASE_COLOR), ("Normal", MP.MP_NORMAL), ("Glow", MP.MP_EMISSIVE_COLOR),
                      ("Roughness", MP.MP_ROUGHNESS), ("Spec", MP.MP_SPECULAR)):
        output(surface, pin, prop)


def create_materials(data, native):
    code, palette, rough, scalars, tint = native
    tools = ue.AssetToolsHelpers.get_asset_tools()
    materials = [require(tools.create_asset(name, ART, ue.Material, ue.MaterialFactoryNew()), name)
                 for name in MATERIALS]
    collar, glass, bone = materials
    # R03 uses thin unclosed strips for the frame on the middle and far LODs.
    collar.set_editor_property("two_sided", True)
    output(node(collar, "VertexColor", -480, -250), "", MP.MP_BASE_COLOR)
    output(node(collar, "Constant", -480, -120, r=.42), "", MP.MP_ROUGHNESS)
    specimen(glass, data, code, scalars, tint)
    dark = rgb(bone, "HornDark", palette[0], -850, -320)
    pale = rgb(bone, "HornPale", palette[1], -850, -150)
    open_mask = node(bone, "VertexColor", -850, -470)
    pigment = custom(bone, "Ram ivory palette", "return lerp(Dark, Pale, pow(saturate(Open), 3));",
                     [("Dark", dark, ""), ("Pale", pale, ""), ("Open", open_mask, "A")], -460, -280)
    output(pigment, "", MP.MP_BASE_COLOR)
    output(scalar(bone, "HornRough", rough, -480, -120), "", MP.MP_ROUGHNESS)
    for mat in materials:
        growth(mat)
        MEL.recompile_material(mat)
        require("GraftGrowth" in {str(name) for name in MEL.get_scalar_parameter_names(mat)} and
                abs(MEL.get_material_default_scalar_parameter_value(mat, "GraftGrowth") - 1.0) < .0001,
                f"{mat.get_name()} GraftGrowth")
    require(abs(MEL.get_material_default_scalar_parameter_value(glass, "ThreadGlow") - THREAD_GLOW) < .0001,
            "ThreadGlow readback")
    color = MEL.get_material_default_vector_parameter_value(glass, "ThreadColor")
    require(all(abs(a - b) < .0001 for a, b in zip((color.r, color.g, color.b), THREAD_COLOR)), "ThreadColor readback")
    return materials


def winding_probe():
    # Same reflected tetrahedron test as the approved shared graft importer.
    check = ue.DynamicMesh()
    buf = ue.GeometryScriptSimpleMeshBuffers()
    buf.vertices = [ue.Vector(*p) for p in ((0, 0, 0), (1, 0, 0), (0, -1, 0), (0, 0, 1))]
    buf.triangles = [ue.IntVector(*t) for t in ((0, 2, 1), (0, 1, 3), (0, 3, 2), (1, 2, 3))]
    ue.GeometryScript_MeshEdits.append_buffers_to_mesh(check, buf, 0)
    nums = [x for x in ue.GeometryScript_MeshQueries.get_mesh_volume_area(check) if isinstance(x, float)]
    require(len(nums) == 2 and abs(nums[1]) > .1, "winding probe")
    return nums[1] < 0


def dynamic(lod, flip):
    mesh = ue.DynamicMesh()
    for slot in range(3):
        tris = [t for t, s in zip(lod["t"], lod["s"]) if s == slot]
        indices = dict.fromkeys(v for tri in tris for v in tri)
        indices = {v: i for i, v in enumerate(indices)}
        buf = ue.GeometryScriptSimpleMeshBuffers()
        buf.vertices = [ue.Vector(*lod["p"][v]) for v in indices]
        buf.normals = [ue.Vector(*lod["n"][v]) for v in indices]
        buf.vertex_colors = [ue.LinearColor(*lod["c"][v]) for v in indices]
        for layer in range(8):
            setattr(buf, f"uv{layer}", [ue.Vector2D(*lod["uv"][v][layer * 2:layer * 2 + 2]) for v in indices])
        buf.triangles = [ue.IntVector(indices[a], indices[c if flip else b], indices[b if flip else c]) for a, b, c in tris]
        ue.GeometryScript_MeshEdits.append_buffers_to_mesh(mesh, buf, slot)
    require(mesh.get_triangle_count() == len(lod["t"]), "dynamic buffer did not preserve all triangles")
    return mesh


def animated_bounds(mesh, data):
    animated = [[pick(proof["animated_bounds_cm"][axis][edge] for proof in data["proof"])
                 for edge, pick in enumerate((min, max))] for axis in range(3)]
    built = mesh.get_bounds()
    center, extent = (built.origin.x, built.origin.y, built.origin.z), (
        built.box_extent.x, built.box_extent.y, built.box_extent.z)
    rest = [[c - e, c + e] for c, e in zip(center, extent)]
    expected = [[pick(proof["rest_bounds_cm"][axis][edge] for proof in data["proof"])
                 for edge, pick in enumerate((min, max))] for axis in range(3)]
    # The asset may derive its stock bounds from LOD0 alone or the complete set of LODs.
    require(all(abs(rest[a][e] - expected[a][e]) <= .2 for a in range(3) for e in range(2)), f"base bounds {rest}")
    padding = .25
    mesh.set_editor_property("negative_bounds_extension",
                             ue.Vector(*(max(0.0, r[0] - a[0]) + padding for r, a in zip(rest, animated))))
    mesh.set_editor_property("positive_bounds_extension",
                             ue.Vector(*(max(0.0, a[1] - r[1]) + padding for r, a in zip(rest, animated))))
    return animated


def verify_animated_bounds(mesh, animated):
    extended = mesh.get_bounds()
    for axis, pair in zip("xyz", animated):
        center = getattr(extended.origin, axis)
        extent = getattr(extended.box_extent, axis)
        require(center - extent <= pair[0] and center + extent >= pair[1], f"WPO bounds {axis}")


def static_mesh(data, models, materials):
    options = ue.GeometryScriptCreateNewStaticMeshAssetOptions()
    options.enable_collision = False
    options.enable_nanite = False
    ok = ue.GeometryScriptOutcomePins.SUCCESS
    mesh, result = ue.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(models[0], ART + "/" + MESH, options)
    require(mesh and result == ok, "create static mesh")
    editor = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    reduction = ue.EditorScriptingMeshReductionOptions()
    reduction.auto_compute_lod_screen_size = False
    reduction.reduction_settings = [ue.EditorScriptingMeshReductionSettings(1., screen) for screen in data["screen_sizes"]]
    require(editor.set_lods_with_notification(mesh, reduction, False) == 3, "allocate LODs")
    write = ue.GeometryScriptCopyMeshToAssetOptions()
    write.replace_materials, write.emit_transaction = False, False
    mesh.set_editor_property("static_materials", [ue.StaticMaterial(mat, name) for mat, name in zip(materials, data["slots"])])
    for index, model in enumerate(models):
        lod = ue.GeometryScriptMeshWriteLOD()
        lod.lod_index = index
        _, result = ue.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(model, mesh, write, lod, True)
        require(result == ok, f"copy LOD {index}")
        build = editor.get_lod_build_settings(mesh, index)
        build.use_full_precision_u_vs, build.generate_lightmap_u_vs = True, False
        editor.set_lod_build_settings(mesh, index, build)
        require(mesh.get_num_sections(index) == 3, f"LOD {index} section count")
        for section in range(3):
            editor.set_lod_material_slot(mesh, section, index, section)
    animated = animated_bounds(mesh, data)
    editor.remove_collisions(mesh)
    require(editor.set_lod_screen_sizes(mesh, data["screen_sizes"]), "set LOD screens after collision rebuild")
    screens = editor.get_lod_screen_sizes(mesh)
    require(len(screens) == 3 and all(abs(a - b) < .00001 for a, b in zip(screens, data["screen_sizes"])),
            f"LOD screen readback {screens}")
    require(editor.get_simple_collision_count(mesh) == 0, "collision readback")
    verify_animated_bounds(mesh, animated)
    require([str(material.material_slot_name) for material in mesh.static_materials] == data["slots"], "slot names")
    for index, lod in enumerate(data["lods"]):
        build = editor.get_lod_build_settings(mesh, index)
        require(build.use_full_precision_u_vs and not build.generate_lightmap_u_vs and
                editor.get_num_uv_channels(mesh, index) == 8, f"LOD {index} authored UV channels")
        require(mesh.get_num_triangles(index) == len(lod["t"]) and mesh.get_num_sections(index) == 3
                and [editor.get_lod_material_slot(mesh, index, s) for s in range(3)] == [0, 1, 2],
                f"LOD {index} triangle or slot readback")
    return mesh


def main():
    preflight()
    data = load_geometry()
    reference_bone(data)
    native = native_materials()
    flip = winding_probe()
    models = [dynamic(lod, flip) for lod in data["lods"]]
    preflight()
    materials = create_materials(data, native)
    mesh = static_mesh(data, models, materials)
    assets = (*materials, mesh)
    require([asset.get_path_name().split(".")[0] for asset in assets] ==
            [ART + "/" + name for name in DESTINATIONS], "save allowlist")
    for asset in assets:
        require(EAL.save_loaded_asset(asset, only_if_is_dirty=False), "save " + asset.get_path_name())
    ue.log(f"PDMERGE_RAM_CRAWLER saved {MESH}, triangles {[len(lod['t']) for lod in data['lods']]}")


if __name__ == "__main__":
    main()
