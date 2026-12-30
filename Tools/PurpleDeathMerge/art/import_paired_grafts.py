"""New-only Unreal 5.5 import for both fitted grafts. Run only on the lead's import pass."""
from pathlib import Path
import sys

import unreal as ue

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import paired_graft_contract as gf
from paired_graft_contract import ART, UNIT, DESTINATIONS, THREAD_COLOR, THREAD_THICKNESS, require

GLASS_TEMPLATE = ART + "/MI_PDMerge_SpecimenGlass"
GLASS_PARENT = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Tests/Glass/M_PDG_SpecimenGlass"
SKIN_PARENT = UNIT + "/Shared/M_PD_UnitSkin"
THREAD_GLOW = gf.THREAD_GLOWS[0]
EAL, MEL, MP = ue.EditorAssetLibrary, ue.MaterialEditingLibrary, ue.MaterialProperty


def preflight():
    content = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_content_dir()))
    conflicts = gf.conflicts(content,EAL.does_asset_exist)
    require(not conflicts, f"existing destinations {conflicts}")


def reference_bone(data, host):
    path = f"{UNIT}/{host}/SK_PD_{host}"
    mesh = require(ue.load_asset(path),path)
    bones = ue.SkeletonModifier()
    require(bones.set_skeletal_mesh(mesh), f"read the {host} reference skeleton")
    require(str(bones.get_parent_name("body")) == "root", "body parent")
    pose = bones.get_bone_transform("body", True)
    expected = ue.Vector(*data["origin_cm"])
    require((pose.translation - expected).length() < .01, f"body reference translation {pose.translation}")
    quat = pose.rotation
    require(max(abs(quat.x), abs(quat.y), abs(quat.z), abs(abs(quat.w) - 1)) < .0001, f"body rotation {quat}")
    require((pose.scale3d - ue.Vector(1, 1, 1)).length() < .0001, "body reference scale")
    return mesh


def specimen_source():
    glass = require(ue.load_asset(GLASS_TEMPLATE), GLASS_TEMPLATE)
    parent = glass.get_editor_property("parent")
    require(isinstance(parent, ue.Material) and parent.get_path_name().split(".")[0] == GLASS_PARENT,
            "saved Merge glass has the specimen master")
    base = require(MEL.get_material_property_input_node(parent, MP.MP_BASE_COLOR), "specimen surface expression")
    require(isinstance(base, ue.MaterialExpressionCustom), "specimen shader is a Custom expression")
    code = base.get_editor_property("code")
    # Read the saved, approved parent. Refuse an incompatible graph instead of importing a substitute.
    require("FGlassThread" in code and "Glow = ThreadColor" in code and "normalize(LocalN)" in code, "specimen code")
    scalars = {}
    for name in ("ThreadTurns", "ThreadTilt", "Smoke", "Rough"):
        require(name in {str(n) for n in MEL.get_scalar_parameter_names(glass)}, f"specimen parameter {name}")
        scalars[name] = MEL.get_material_instance_scalar_parameter_value(glass, name)
    require("GlassTint" in {str(n) for n in MEL.get_vector_parameter_names(glass)}, "specimen tint parameter")
    tint = MEL.get_material_instance_vector_parameter_value(glass, "GlassTint")
    return code, scalars, tint


SKIN_SCALARS = ("FilmTiling","Relief","HornRough","BeatGlow","RoughDull","RoughWet",
                "SpecAlive","SpecWet","SkinLift","ShadeLift","GlowStrength")
SKIN_VECTORS = ("HornDark","HornPale","GlowColor")
SKIN_MAPS = ("NormalMap","MaskMap")


def skin_source():
    master = require(ue.load_asset(SKIN_PARENT),SKIN_PARENT)
    paint = require(MEL.get_material_property_input_node(master,MP.MP_BASE_COLOR),"unit skin surface expression")
    require(isinstance(paint,ue.MaterialExpressionMaterialFunctionCall),"unit skin function call")
    function = require(paint.get_editor_property("material_function"),"native wet skin function")
    require(function.get_name()=="MF_PD_Skin","native wet skin function identity")
    return function


def native_skin(host,mesh,slot):
    path = f"{UNIT}/{host}/MI_PD_{host}_{slot}"
    material = require(ue.load_asset(path),path)
    require(any(m.material_interface==material for m in mesh.materials),f"{host} uses {slot} instance on TrackMesh")
    require(material.get_editor_property("parent").get_path_name().split(".")[0]==SKIN_PARENT,
            f"{host} {slot} parent")
    def read(wanted,list_names,get_value):
        names = {str(n) for n in list_names(material)}
        require(not(set(wanted)-names),f"{path} missing params {set(wanted)-names}")
        return {key:get_value(material,key) for key in wanted}
    numbers = read((*SKIN_SCALARS,"BoneFromAlpha"),MEL.get_scalar_parameter_names,
                   MEL.get_material_instance_scalar_parameter_value)
    colors = read(SKIN_VECTORS,MEL.get_vector_parameter_names,MEL.get_material_instance_vector_parameter_value)
    textures = read(SKIN_MAPS,MEL.get_texture_parameter_names,MEL.get_material_instance_texture_parameter_value)
    require(all(textures.values()),f"{path} native atlas textures")
    require(abs(numbers["BoneFromAlpha"]-(1. if slot=="Bone" else 0.))<1e-4,f"{path} BoneFromAlpha")
    require(0 < numbers["HornRough"] <= 1 and 0 < colors["HornDark"].r < colors["HornPale"].r,f"{path} horn values")
    return numbers,colors,textures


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


def custom(mat, text, code, sources, x, y, outputs=(),return_type=None):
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
                  output_type=return_type or ue.CustomMaterialOutputType.CMOT_FLOAT3, additional_outputs=extra)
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


def growth(mat,glass_mode=None):
    value = scalar(mat, "GraftGrowth", 1.0, -900, 0)
    value.set_editor_property("slider_min", 0.0)
    value.set_editor_property("slider_max", 1.0)
    inputs = [("Growth", value, "")]
    offset = 1 if glass_mode is None else 0
    inputs += [(f"U{i}", node(mat, "TextureCoordinate", -900, 110 + i * 95, coordinate_index=i+offset), "")
               for i in range(6)]
    if glass_mode is None:
        inputs.append(("Meta",node(mat,"TextureCoordinate",-900,690,coordinate_index=7),""))
    local = custom(mat, "Body-space growth keys in cm", gf.shader(glass_mode), inputs, -620, 0)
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


def master_skin(name, function, bone, atlas):
    tools = ue.AssetToolsHelpers.get_asset_tools()
    mat = require(tools.create_asset(name,ART,ue.Material,ue.MaterialFactoryNew()),name)
    mat.set_editor_property("two_sided",not bone)
    st = ue.MaterialSamplerType
    texture = {}
    for i, (parameter, sampler) in enumerate((("NormalMap",st.SAMPLERTYPE_NORMAL),("MaskMap",st.SAMPLERTYPE_MASKS))):
        texture[parameter] = node(mat,"TextureSampleParameter2D",-1580,-450-i*160,parameter_name=parameter,
                                  texture=atlas[parameter],sampler_type=sampler)
    # Native MF_PD_Skin cubes Open. The exposed graft surface needs the worn end of that curve.
    code = ("return float4(clamp(0.86 + 0.138 * saturate(M.r),0.94,0.998),0.0,0.0,1.0);"
            if bone else "return float4(M.r,M.g,0.0,0.0);")
    masks = custom(mat,"Worn ivory" if bone else "Native flesh atlas masks",code,
                   [("M",texture["MaskMap"],"RGB")],-1320,-560,return_type=ue.CustomMaterialOutputType.CMOT_FLOAT4)
    skin = node(mat,"MaterialFunctionCall",-900,-440)
    skin.set_material_function(function)
    connect(texture["NormalMap"],"RGB",skin,"NormalMap")
    connect(masks,"",skin,"Masks")
    neutral = node(mat,"Constant",-1240,-230,r=0.)
    connect(neutral,"",skin,"Wither")
    connect(neutral,"",skin,"Beat")
    if bone:
        output(skin,"BaseColor",MP.MP_BASE_COLOR)
    else:
        frame = custom(mat,"Dark Crawler frame","return Skin * lerp(0.25,1.0,Flesh);",
                       [("Skin",skin,"BaseColor"),("Flesh",node(mat,"VertexColor",-1120,-810),"A")],-650,-525)
        output(frame,"",MP.MP_BASE_COLOR)
    for label, prop in (("Normal",MP.MP_NORMAL),("Roughness",MP.MP_ROUGHNESS),("Specular",MP.MP_SPECULAR),
                        ("AO",MP.MP_AMBIENT_OCCLUSION),("Emissive",MP.MP_EMISSIVE_COLOR)):
        output(skin,label,prop)
    growth(mat)
    MEL.recompile_material(mat)
    scalar_back(mat,"GraftGrowth",1.)
    return mat


def components(color):
    return color.r,color.g,color.b,color.a


def scalar_back(material,key,value,instance=False):
    lookup = MEL.get_material_instance_scalar_parameter_value if instance else MEL.get_material_default_scalar_parameter_value
    require(key in {str(name) for name in MEL.get_scalar_parameter_names(material)}
            and abs(lookup(material,key)-value)<.0001,f"{material.get_name()} {key} readback")


def vector_back(material,key,value,instance=False):
    lookup = MEL.get_material_instance_vector_parameter_value if instance else MEL.get_material_default_vector_parameter_value
    require(key in {str(name) for name in MEL.get_vector_parameter_names(material)}
            and all(abs(a-b)<.0001 for a,b in zip(components(lookup(material,key)),components(value))),
            f"{material.get_name()} {key} readback")


def skin_instance(name,parent,native):
    tools = ue.AssetToolsHelpers.get_asset_tools()
    instance = require(tools.create_asset(name,ART,ue.MaterialInstanceConstant,
                       ue.MaterialInstanceConstantFactoryNew()),name)
    MEL.set_material_instance_parent(instance,parent)
    numbers,colors,textures = native
    # UE 5.5 setters can return false for a successful change. Verify after updating.
    for key,value in numbers.items():
        MEL.set_material_instance_scalar_parameter_value(instance,key,value)
    for key,value in colors.items():
        MEL.set_material_instance_vector_parameter_value(instance,key,value)
    for key,value in textures.items():
        MEL.set_material_instance_texture_parameter_value(instance,key,value)
    MEL.update_material_instance(instance)
    require(instance.get_editor_property("parent")==parent,f"{name} parent readback")
    for key,value in numbers.items():
        scalar_back(instance,key,value,True)
    for key,value in colors.items():
        vector_back(instance,key,value,True)
    for key,value in textures.items():
        require(MEL.get_material_instance_texture_parameter_value(instance,key)==value,f"{name} {key} readback")
    scalar_back(instance,"GraftGrowth",1.,True)
    return instance


def glass_material(name,host,data,native):
    tools = ue.AssetToolsHelpers.get_asset_tools()
    mat = require(tools.create_asset(name,ART,ue.Material,ue.MaterialFactoryNew()),name)
    code,scalars,tint = native
    specimen(mat,data,code,scalars,tint)
    growth(mat,gf.JEWEL if host=="QuillWalker" else gf.KEYS)
    MEL.recompile_material(mat)
    for key,value in dict(scalars,GraftGrowth=1.,ThreadGlow=THREAD_GLOW,ThreadThickness=THREAD_THICKNESS).items():
        scalar_back(mat,key,value)
    for key,value in dict(ThreadColor=ue.LinearColor(*THREAD_COLOR,1),GlassTint=tint,
                          HeadCentre=ue.LinearColor(*data["donor_head"]["centre_cm"],1),
                          HeadRadii=ue.LinearColor(*data["donor_head"]["radii_cm"],1)).items():
        vector_back(mat,key,value)
    require(not mat.get_editor_property("tangent_space_normal"),f"{name} specimen normal space")
    return mat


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
    require(any(all(abs(rest[a][e]-candidate[a][e])<=.2 for a in range(3) for e in range(2))
                for candidate in (expected,data["proof"][0]["rest_bounds_cm"])),f"base bounds {rest}")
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


def static_mesh(name, data, models, materials):
    options = ue.GeometryScriptCreateNewStaticMeshAssetOptions()
    options.enable_collision = False
    options.enable_nanite = False
    ok = ue.GeometryScriptOutcomePins.SUCCESS
    mesh, result = ue.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(models[0], ART + "/" + name, options)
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
        build.recompute_normals,build.recompute_tangents = False,True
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
    require([material.material_interface for material in mesh.static_materials]==materials,"slot material readback")
    for index, lod in enumerate(data["lods"]):
        build = editor.get_lod_build_settings(mesh, index)
        require(build.use_full_precision_u_vs and not build.generate_lightmap_u_vs and
                not build.recompute_normals and build.recompute_tangents and
                editor.get_num_uv_channels(mesh, index) == 8, f"LOD {index} authored UV channels")
        require(mesh.get_num_triangles(index) == len(lod["t"]) and mesh.get_num_sections(index) == 3
                and [editor.get_lod_material_slot(mesh, index, s) for s in range(3)] == [0, 1, 2],
                f"LOD {index} triangle or slot readback")
    return mesh


def main():
    preflight()
    payloads = {host:gf.load_geometry(HERE,host) for host in gf.HOSTS}
    hosts = {host:reference_bone(data,host) for host,data in payloads.items()}
    skins = {host:[native_skin(host,mesh,slot) for slot in ("Flesh","Bone")] for host,mesh in hosts.items()}
    native_glass = specimen_source()
    function = skin_source()
    flip = winding_probe()
    models = {host:[dynamic(lod,flip) for lod in data["lods"]] for host,data in payloads.items()}
    preflight()
    masters = [master_skin(name,function,bool(i),skins["Ram"][i][2]) for i,name in enumerate(gf.MASTERS)]
    assets = list(masters)
    for host,data in payloads.items():
        collar,glass,bone,mesh = gf.names(host)
        materials = [skin_instance(collar,masters[0],skins[host][0]),
                     glass_material(glass,host,data,native_glass),
                     skin_instance(bone,masters[1],skins[host][1])]
        assets.extend([*materials,static_mesh(mesh,data,models[host],materials)])
    require([asset.get_path_name().split(".")[0] for asset in assets] ==
            [ART + "/" + name for name in DESTINATIONS], "save allowlist")
    for asset in assets:
        require(EAL.save_loaded_asset(asset, only_if_is_dirty=False), "save " + asset.get_path_name())
    for host,data in payloads.items():
        ue.log(f"PDMERGE_PAIRED saved {gf.names(host)[-1]}, triangles {[len(lod['t']) for lod in data['lods']]}")


if __name__ == "__main__":
    main()
