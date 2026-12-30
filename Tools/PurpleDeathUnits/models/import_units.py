"""Makes the skeletal meshes of the Purple Death units from Meshes/<Unit>.json, with skeleton, physics asset, sockets, detail levels, textures and material instances.
Run by run_ue.sh, without the graphics card. PDU_UNITS=Crawler,Ram; PDU_STEPS=materials,meshes; PDU_STEPS=bounds sets only the room around a mesh that exists, PDU_STEPS=physics makes only its bodies again, PDU_STEPS=sockets adds only missing sockets. Writes only below /Game/RTS_Survival/Units/PurpleDeath.
The skeleton grows from a seed mesh with the one bone `root` (make_seed.py), so every bone has the axes of the mesh: no turned bones for the leg code."""
import math
import os
import sys

import unreal

sys.dont_write_bytecode = True
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathUnits/models")
from unit_common import *

STEPS = os.environ.get("PDU_STEPS", "materials,meshes").split(",")
eal, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
subsystem = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
new_assets, weights_of = unreal.GeometryScript_NewAssetUtils, unreal.GeometryScript_BoneWeights
PLAIN = "/Engine/EngineMaterials/WorldGridMaterial"
fails = []


def check(ok, what):
    if not ok:
        fails.append(what)
        unreal.log_error("PDU_FAIL " + what)
    return ok


def save(path):
    check(eal.save_asset(path, False), "save " + path)


def run_task(**values):
    task = unreal.AssetImportTask()
    for key, value in dict(automated=True, replace_existing=True, save=False, **values).items():
        task.set_editor_property(key, value)
    tools.import_asset_tasks([task])


# ------------------------------------------------------------------------------------------------ textures and materials
def master():
    """The wet skin has no shaders for meshes with bones and other maps use it, so the units get a copy that has them. The skin itself is the shared function MF_PD_Skin."""
    if not eal.does_asset_exist(SKIN):
        check(eal.duplicate_asset(WET, SKIN), "copy of the wet master")
        m = unreal.load_asset(SKIN)
        m.set_editor_property("used_with_skeletal_mesh", True)
        mel.recompile_material(m)
        save(SKIN)
    return unreal.load_asset(SKIN)


def instance(path, parent, numbers=(), vectors=(), textures=(), switches=()):
    name = path.split("/")[-1]
    mi = unreal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(name, path[:-len(name) - 1], unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    for key, value in dict(switches).items():
        mel.set_material_instance_static_switch_parameter_value(mi, key, value)
        check(mel.get_material_instance_static_switch_parameter_value(mi, key) == value, "%s %s" % (name, key))
    for key, value in dict(numbers).items():
        mel.set_material_instance_scalar_parameter_value(mi, key, value)
        check(abs(mel.get_material_instance_scalar_parameter_value(mi, key) - value) < 1e-3, "%s %s" % (name, key))
    for key, value in dict(vectors).items():
        mel.set_material_instance_vector_parameter_value(mi, key, unreal.LinearColor(*value, 1))
        check(abs(mel.get_material_instance_vector_parameter_value(mi, key).b - value[2]) < 1e-2, "%s %s" % (name, key))
    for key, value in dict(textures).items():
        mel.set_material_instance_texture_parameter_value(mi, key, value)
        check(mel.get_material_instance_texture_parameter_value(mi, key) == value, "%s %s" % (name, key))
    mel.update_material_instance(mi)
    save(path)
    print("PDU instance", name, dict(numbers))


def uniform():
    """The taken soldier's stained uniform: his own material with another picture. His assets stay as they are."""
    parent, key, picture, path = UNIFORM
    run_task(filename=ROOT + "Textures/T_PD_HuskSquad_Uniform.png", destination_path=picture.rsplit("/", 1)[0], destination_name=picture.rsplit("/", 1)[1])
    texture = unreal.load_asset(picture)
    if check(texture, "texture " + picture):
        texture.set_editor_property("srgb", True)
        texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_CHARACTER)
        save(picture)
        instance(path, unreal.load_asset(parent), textures={key: texture})


shared = set()


def materials(unit, d):
    look, numbers_like = {}, {}
    if "like" in d:                                                               # an existing body with its own pictures and settings
        model, m = unreal.load_asset(d["like"]), master()
        numbers_like = {str(k): mel.get_material_instance_scalar_parameter_value(model, k) for k in mel.get_scalar_parameter_names(m) if k in mel.get_scalar_parameter_names(model)}
        look = {k: mel.get_material_instance_texture_parameter_value(model, k) for k in ("NormalMap", "MaskMap")}
        numbers_like = {k: v for k, v in numbers_like.items() if k not in LOOK and k != "FilmTiling"}
        print("PDU like", d["like"], numbers_like, [t.get_path_name() for t in look.values()])
    for kind, key in (() if look else (("N", "NormalMap"), ("M", "MaskMap"))):
        whose = TEXTURES.get(unit, unit)
        path = "%s/%s/T_PD_%s_%s" % (HOME, FOLDER.get(unit, unit), whose, kind)
        if path not in shared:
            run_task(filename=ROOT + "Textures/T_PD_%s_%s.png" % (whose, kind), destination_path=path.rsplit("/", 1)[0], destination_name=path.rsplit("/", 1)[1])
        shared.add(path)
        texture = unreal.load_asset(path)
        if check(texture, "texture " + path):
            normal = kind == "N"
            texture.set_editor_property("srgb", False)
            texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP if normal else unreal.TextureCompressionSettings.TC_MASKS)
            texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if normal else unreal.TextureGroup.TEXTUREGROUP_WORLD)
            save(path)
            look[key] = texture
    for slot in d["slots"]:
        path = material(unit, slot)
        if path in shared:
            continue
        shared.add(path)
        if slot == "Armour":
            instance(path, unreal.load_asset(ARMOUR[0]), textures={k: unreal.load_asset(v) for k, v in ARMOUR[1].items()})
        elif slot == "Glass":
            instance(path, unreal.load_asset(PODS if d.get("pods") else GLASS + "M_PDG_SpecimenGlass"), d.get("glass", {}), dict(HeadCentre=d["head"]["centre_cm"], HeadRadii=d["head"]["radii_cm"]), switches=dict(Skinned=True))
        elif slot == "Vein":
            instance(path, unreal.load_asset(VEIN), dict(RED["numbers"], LineRadius=d["line_radius_cm"]), RED["vectors"])
        elif slot == "Plate":
            instance(path, unreal.load_asset(GLASS + "M_PDG_VolcanicGlass"), BLACK.get(unit, {}), switches=dict(Skinned=True))
        else:
            horn = slot in ("Bone", "Quill")
            numbers = dict(LOOK, BoneFromAlpha=1.0 if horn else 0.0, FilmTiling=round(max(1.0, d["uv"]["metres_per_uv"] / FILM[unit]), 2))
            if horn:
                numbers.update(HornRough=.40)
            if slot == "Wound":
                numbers.update(GlowStrength=.6)                                   # to be seen, not neon
            numbers.update(numbers_like)
            pale = PALE.get(unit, {}) if slot == "Flesh" else {}
            numbers.update(pale.get("numbers", {}))
            instance(path, master(), numbers, pale.get("vectors", {}), look)


# ------------------------------------------------------------------------------------------------ mesh
def only(result, kind):
    return next((x for x in (result if isinstance(result, tuple) else (result,)) if isinstance(x, kind)), None)


def fresh(path):
    if eal.does_asset_exist(path):
        check(eal.delete_asset(path), "delete " + path)


def seed(unit):
    """A mesh and a skeleton with only the bone root."""
    path = asset(unit, "SEED")
    fresh(path)
    fresh(asset(unit, "SKEL"))
    o = unreal.FbxImportUI()
    for key, value in dict(import_mesh=True, import_as_skeletal=True, import_animations=False, import_materials=False, import_textures=False, create_physics_asset=False,
                           mesh_type_to_import=unreal.FBXImportType.FBXIT_SKELETAL_MESH, automated_import_should_detect_type=False).items():
        o.set_editor_property(key, value)
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    try:
        run_task(filename=ROOT + "Work/seed.fbx", destination_path=path.rsplit("/", 1)[0], destination_name=path.rsplit("/", 1)[1], options=o)
    finally:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    mesh = unreal.load_asset(path)
    old = mesh.get_editor_property("skeleton").get_path_name().split(".")[0]
    check(eal.rename_asset(old, asset(unit, "SKEL")), "rename skeleton")
    return mesh


def grow(mesh, d):
    m = unreal.SkeletonModifier()
    check(m.set_skeletal_mesh(mesh), "skeleton modifier")
    place = {b["name"]: b["at"] for b in d["bones"]}
    rows = [b for b in d["bones"] if b["parent"]]
    where = [unreal.Transform(unreal.Vector(*[a - b for a, b in zip(r["at"], place[r["parent"]])]), unreal.Rotator(), unreal.Vector(1, 1, 1)) for r in rows]
    if "leader" in d:                                                             # follows the bones of an existing man, so it needs his turned bones too
        def stand(b):
            t = unreal.Transform()
            t.translation, t.rotation = unreal.Vector(*b["at"]), unreal.Quat(*b["turn"])
            return t
        world = {b["name"]: stand(b) for b in d["bones"]}
        where = [unreal.MathLibrary.make_relative_transform(world[r["name"]], world[r["parent"]]) for r in rows]
    if not rows:                                                                  # only the root, which the seed has
        return mesh.get_editor_property("skeleton")
    check(m.add_bones([r["name"] for r in rows], [r["parent"] for r in rows], where), "add bones")
    check(m.commit_skeleton_to_skeletal_mesh(), "commit bones")
    names = [str(n) for n in m.get_all_bone_names()]
    check(names == [b["name"] for b in d["bones"]], "bone order %s" % names)
    return mesh.get_editor_property("skeleton")


def encoded(q):
    """Unreal takes the curve of screen colours off vertex colours on the way in (not off alpha); these are plain numbers, so it is put on first."""
    return q * 12.92 if q <= .0031308 else 1.055 * q ** (1 / 2.4) - .055


def dynamic(level, slots, flip, bones=True):
    """One detail level as a mesh of the geometry scripts."""
    mesh = unreal.DynamicMesh()
    V3, V2, Colour = unreal.Vector, unreal.Vector2D, unreal.LinearColor
    used = sorted(set(level["s"]))
    for s in used:                                                                # material by material, so that every triangle gets its slot
        faces = [t for t, k in zip(level["t"], level["s"]) if k == s]
        index = {}
        for t in faces:
            for v in t:
                index.setdefault(v, len(index))
        ids = list(index)
        b = unreal.GeometryScriptSimpleMeshBuffers()
        b.vertices = [V3(*level["p"][v]) for v in ids]
        b.normals = [V3(*level["n"][v]) for v in ids]
        b.uv0 = [V2(*level["uv"][v]) for v in ids]
        b.uv1 = b.uv2 = [V2(0, 0)] * len(ids)                                     # the wet skin can morph to a second shape; there is none
        curve = encoded if bones else float                                        # the build of a static mesh puts the curve on again itself
        b.vertex_colors = [Colour(*[curve(q) for q in level["c"][v][:3]], level["c"][v][3]) for v in ids]
        b.triangles = [unreal.IntVector(index[t[0]], index[t[2 if flip else 1]], index[t[1 if flip else 2]]) for t in faces]
        first = unreal.GeometryScript_MeshQueries.get_num_vertex_i_ds(mesh)
        unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(mesh, b, s)
        if not bones:
            continue
        weights_of.mesh_create_bone_weights(mesh)
        for n, v in enumerate(ids):
            row = []
            for bone, share in level["w"][v]:
                w = unreal.GeometryScriptBoneWeight()
                w.bone_index, w.weight = bone, share
                row.append(w)
            weights_of.set_vertex_bone_weights(mesh, first + n, row)
    return mesh


def winding():
    """True when Unreal wants the corners of a triangle the other way round than Blender gives them."""
    b, mesh = unreal.GeometryScriptSimpleMeshBuffers(), unreal.DynamicMesh()
    b.vertices = [unreal.Vector(*p) for p in ((0, 0, 0), (1, 0, 0), (0, -1, 0), (0, 0, 1))]      # outward counterclockwise in Blender, y mirrored
    b.triangles = [unreal.IntVector(*t) for t in ((0, 2, 1), (0, 1, 3), (1, 2, 3), (2, 0, 3))]
    unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(mesh, b, 0)
    numbers = [x for x in unreal.GeometryScript_MeshQueries.get_mesh_volume_area(mesh) if isinstance(x, float)]
    print("PDU winding", numbers)
    return numbers[1] < 0


def physics(unit, d, skeleton, mesh):
    """Unreal makes a body for every bone that has skin, so a stand-in with boxes on the wanted bones gives just those bodies; then they get their real shapes."""
    names, bodies = [b["name"] for b in d["bones"]], BODIES[unit]
    stand = unreal.DynamicMesh()
    count = 0
    for bone in bodies:
        k = names.index(bone)
        unreal.GeometryScript_Primitives.append_box(stand, unreal.GeometryScriptPrimitiveOptions(), unreal.Transform(unreal.Vector(*d["bones"][k]["at"]), unreal.Rotator(), unreal.Vector(1, 1, 1)), 70, 70, 70)
        weights_of.mesh_create_bone_weights(stand)
        for v in range(count, unreal.GeometryScript_MeshQueries.get_num_vertex_i_ds(stand)):
            w = unreal.GeometryScriptBoneWeight()
            w.bone_index, w.weight = k, 1.0
            weights_of.set_vertex_bone_weights(stand, v, [w])
        count = unreal.GeometryScript_MeshQueries.get_num_vertex_i_ds(stand)
    path = asset(unit, "STAND")
    fresh(path)
    fresh(asset(unit, "PHYS"))
    options = unreal.GeometryScriptCreateNewSkeletalMeshAssetOptions()
    options.materials = {"Any": unreal.load_asset(PLAIN)}
    carrier = only(new_assets.create_new_skeletal_mesh_asset_from_mesh_lo_ds([stand], skeleton, path, options), unreal.SkeletalMesh)
    made = subsystem.create_physics_asset(carrier)
    if not check(made, "physics asset"):
        return
    check(eal.rename_asset(made.get_path_name().split(".")[0], asset(unit, "PHYS")), "rename physics asset")
    made = unreal.load_asset(asset(unit, "PHYS"))
    found = {}
    for k in range(40):
        body = unreal.find_object(None, made.get_path_name() + ":SkeletalBodySetup_%d" % k)
        if body:
            found[str(body.get_editor_property("bone_name"))] = body
    check(sorted(found) == sorted(bodies), "bodies %s" % sorted(found))
    light = lambda n: ",bContributeToMass=False" if "root" in bodies and n in NO_MASS else ""
    for bone, shapes in bodies.items():
        x, y, z = d["bones"][names.index(bone)]["at"]
        spheres = ",".join('(Center=(X=%.3f,Y=%.3f,Z=%.3f),Radius=%.3f,Name="%s"%s)' % (sx - x, sy - y, sz - z, r, n, light(n)) for n, sx, sy, sz, r in shapes.get("spheres", ()))
        capsules = []
        for n, a, b, r in shapes.get("capsules", ()):
            way = unreal.Vector(*[q - p for p, q in zip(a, b)])
            long = way.length()
            turn = unreal.MathLibrary.make_rot_from_z(way)
            capsules.append('(Center=(X=%.3f,Y=%.3f,Z=%.3f),Rotation=(Pitch=%.4f,Yaw=%.4f,Roll=%.4f),Radius=%.3f,Length=%.3f,Name="%s"%s)' % (
                (a[0] + b[0]) / 2 - x, (a[1] + b[1]) / 2 - y, (a[2] + b[2]) / 2 - z, turn.pitch, turn.yaw, turn.roll, r, long, n, light(n)))
        geometry = found[bone].get_editor_property("agg_geom")
        geometry.import_text("(SphereElems=(%s),BoxElems=,SphylElems=(%s),ConvexElems=)" % (spheres, ",".join(capsules)))
        found[bone].set_editor_property("agg_geom", geometry)
        found[bone].set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)      # as on the tanks: shells meet the shapes
        print("PDU body", bone, found[bone].get_editor_property("agg_geom").export_text()[:600])
    check(subsystem.assign_physics_asset(mesh, made), "assign physics asset")
    save(asset(unit, "PHYS"))
    check(eal.delete_asset(path), "delete stand-in")


def room(unit, mesh):
    """Larger bounds for units that bend far out of their mesh."""
    if unit in ROOM:
        for key, value in zip(("positive_bounds_extension", "negative_bounds_extension"), ROOM[unit]):
            mesh.set_editor_property(key, unreal.Vector(*value))


def mesh_asset(unit, d):
    path = asset(unit, "SK")
    fresh(path)
    carrier = seed(unit)
    skeleton = grow(carrier, d)
    flip = winding()
    levels = [dynamic(q, d["slots"], flip) for q in d["lods"]]
    options = unreal.GeometryScriptCreateNewSkeletalMeshAssetOptions()
    options.enable_recompute_normals, options.enable_recompute_tangents = False, True
    options.materials = {slot: unreal.load_asset(material(d.get("materials_of", unit), slot)) or unreal.load_asset(PLAIN) for slot in d["slots"]}
    mesh = only(new_assets.create_new_skeletal_mesh_asset_from_mesh_lo_ds(levels, skeleton, path, options), unreal.SkeletalMesh)
    if not check(mesh, "mesh " + unit):
        return
    levels_info = []
    for size, info in zip(SCREEN[unit], mesh.get_editor_property("lod_info")):
        info = info.copy()
        screen = info.get_editor_property("screen_size").copy()
        screen.set_editor_property("default", size)
        info.set_editor_property("screen_size", screen)
        levels_info.append(info)
    mesh.set_editor_property("lod_info", levels_info)
    sockets(mesh, d)
    if unit in BODIES:
        physics(unit, d, skeleton, mesh)
    room(unit, mesh)
    save(asset(unit, "SKEL"))
    save(path)
    check(eal.delete_asset(asset(unit, "SEED")), "delete seed")
    print("PDU mesh", unit, "levels", subsystem.get_lod_count(mesh), "slots", [str(m.material_slot_name) for m in mesh.materials], "sockets", mesh.num_sockets())


def sockets(mesh, d):
    for s in d["sockets"]:
        at = d["bones"][[b["name"] for b in d["bones"]].index(s["bone"])]["at"]
        check(unreal.AircraftCannonPodsEditorLibrary.set_skeletal_mesh_socket(mesh, s["name"], s["bone"], unreal.Vector(*[a - b for a, b in zip(s["at"], at)]),
                                                                              unreal.Rotator(pitch=s["pitch"], yaw=s["yaw"], roll=0)), "socket " + s["name"])      # Python itself cannot name a socket


def still_asset(unit, d):
    """A mesh without bones: the pod in flight. It is moved by its projectile and touches nothing itself."""
    path = asset(unit, "SM")
    fresh(path)
    flip = winding()
    levels = [dynamic(q, d["slots"], flip, bones=False) for q in d["lods"]]
    options = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    options.enable_recompute_normals, options.enable_recompute_tangents = False, True
    options.enable_nanite, options.enable_collision = False, False
    mesh = only(new_assets.create_new_static_mesh_asset_from_mesh(levels[0], path, options), unreal.StaticMesh)
    if not check(mesh, "mesh " + unit):
        return
    editor = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    rows = [unreal.EditorScriptingMeshReductionSettings(1.0, s) for s in SCREEN[unit]]      # makes the places for the levels, which are then filled with our own
    reduction = unreal.EditorScriptingMeshReductionOptions()
    reduction.auto_compute_lod_screen_size, reduction.reduction_settings = False, rows
    check(editor.set_lods_with_notification(mesh, reduction, False) == len(levels), "places for levels")
    write = unreal.GeometryScriptCopyMeshToAssetOptions()
    write.enable_recompute_normals, write.enable_recompute_tangents = False, True
    write.replace_materials, write.emit_transaction = False, False
    for k, q in enumerate(levels):
        lod = unreal.GeometryScriptMeshWriteLOD()
        lod.lod_index = k
        unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(q, mesh, write, lod)
    mesh.set_editor_property("static_materials", [unreal.StaticMaterial(unreal.load_asset(asset(unit, "MI") + "_" + s), s) for s in d["slots"]])
    save(path)
    print("PDU still mesh", unit, "levels", editor.get_lod_count(mesh), [mesh.get_num_triangles(k) for k in range(editor.get_lod_count(mesh))], "slots", [str(m.material_slot_name) for m in mesh.static_materials])


for name in UNITS:
    if STEPS == ["bounds"]:
        known = unreal.load_asset(asset(name, "SK"))
        if check(known and name in ROOM, "no mesh or no room for " + name):
            room(name, known)
            save(asset(name, "SK"))
            print("PDU room", name, known.get_bounds().origin, known.get_bounds().box_extent)
        continue
    if STEPS == ["sockets"]:                                                      # only sockets that the mesh does not have yet
        known = unreal.load_asset(asset(name, "SK"))
        if check(known, "no mesh for " + name):
            have = {str(known.get_socket_by_index(k).socket_name) for k in range(known.num_sockets())}
            more = [s for s in record(name)["sockets"] if s["name"] not in have]
            sockets(known, dict(record(name), sockets=more))
            save(asset(name, "SK"))
            print("PDU sockets", name, "new", [s["name"] for s in more])
        continue
    if STEPS == ["physics"]:                                                      # only the bodies; the mesh finds them again by their name and is not saved
        known = unreal.load_asset(asset(name, "SK"))
        if check(known and name in BODIES, "no mesh or no bodies for " + name):
            physics(name, record(name), known.get_editor_property("skeleton"), known)
        continue
    data = record(name)
    if "materials" in STEPS and "materials_of" not in data:
        materials(name, data)
        if name == "HuskSquad_A":
            uniform()
    if "meshes" in STEPS:
        (still_asset if data.get("static") else mesh_asset)(name, data)
print("PDU_DONE bad=%d %s" % (len(fails), fails))
