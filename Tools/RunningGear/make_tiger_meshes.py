"""Builds the skeleton, mesh (3 detail levels), physics asset and material of the Tiger H1 with real track links.
Run headless: UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=.../make_tiger_meshes.py -nullrhi"""
import math
import sys
import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/RunningGear")
import link_path
import tiger_physics

TIGER = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/Tiger/"
OUT = TIGER + "LiveTracks/"
OLD_MESH = TIGER + "Meshes/DessertTracks/SK_DessertTiger_Tracks"
OLD_PHYS = TIGER + "Meshes/DessertTracks/Phy_DessertTiger_Tracks"
SHEET = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/DerivedUsedMutlipleTimes/MI_PanzerIVTracks"
SIDES = (("T_L", -125.5, 2), ("T_R", 125.5, 1))      # link bone prefix, middle of the track, material slot
HALF_WIDTH, HALF_THICK, PLATE_TOP = 34.5, 2.3, 0.7
EAL, ME = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
MESHES, WEIGHTS = unreal.GeometryScript_MeshEdits, unreal.GeometryScript_BoneWeights


def say(*parts):
    print("ZZ", *parts)


def duplicate(old, new):
    if EAL.does_asset_exist(new):
        EAL.delete_asset(new)
    return EAL.duplicate_asset(old, new)


def only(result, kind):
    return next(x for x in (result if isinstance(result, tuple) else (result,)) if isinstance(x, kind))


# ---------------------------------------------------------------------------------------------- material
def make_material():
    path = OUT + "M_TrackLinks"
    sheet = unreal.load_asset(SHEET)
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        "M_TrackLinks", OUT[:-1], unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("used_with_skeletal_mesh", True)
    for name, prop, sampler, y in (("Diffuse", unreal.MaterialProperty.MP_BASE_COLOR, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, 0),
                                   ("Normal", unreal.MaterialProperty.MP_NORMAL, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, 300)):
        node = ME.create_material_expression(material, unreal.MaterialExpressionTextureSampleParameter2D, -500, y)
        node.set_editor_property("parameter_name", name)
        node.set_editor_property("texture", ME.get_material_instance_texture_parameter_value(sheet, name))
        node.set_editor_property("sampler_type", sampler)
        ME.connect_material_property(node, "RGB", prop)
    for name, value, prop, y in (("Metallic", 0.6, unreal.MaterialProperty.MP_METALLIC, 600),
                                 ("Roughness", 0.55, unreal.MaterialProperty.MP_ROUGHNESS, 700)):
        node = ME.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -500, y)
        node.set_editor_property("parameter_name", name)
        node.set_editor_property("default_value", value)
        ME.connect_material_property(node, "", prop)
    ME.recompile_material(material)
    EAL.save_loaded_asset(material)
    return material


# ---------------------------------------------------------------------------------------------- skeleton
def link_transform(link, side_y):
    x, z, dir_x, dir_z = link
    # A turn around the vehicle's right axis that points X along the link.
    angle = math.atan2(-dir_z, dir_x)
    return unreal.Transform(unreal.Vector(x, side_y, z), unreal.Quat(0, math.sin(angle / 2), 0, math.cos(angle / 2)).rotator())


def make_skeleton(links):
    skeleton = duplicate(unreal.load_asset(OLD_MESH).get_editor_property("skeleton").get_path_name().split(".")[0],
                         OUT + "SKEL_TigerH1_LiveTracks")
    # A mesh of its own to add the bones to: a copy of the old mesh would change the skeleton of the regular Tiger.
    carrier_path = OUT + "SK_TigerH1_BoneCarrier"
    if EAL.does_asset_exist(carrier_path):
        EAL.delete_asset(carrier_path)
    carrier = only(unreal.GeometryScript_NewAssetUtils.create_new_skeletal_mesh_asset_from_mesh_lo_ds(
        [wheels(unreal.load_asset(OLD_MESH), 0)], skeleton, carrier_path,
        unreal.GeometryScriptCreateNewSkeletalMeshAssetOptions()), unreal.SkeletalMesh)
    modifier = unreal.SkeletonModifier()
    say("set mesh", modifier.set_skeletal_mesh(carrier))
    root = modifier.get_bone_transform("Root", True)
    names, transforms = [], []
    for prefix, side_y, _ in SIDES:
        for number, link in enumerate(links, 1):
            names.append("%s%d" % (prefix, number))
            transforms.append(link_transform(link, side_y).make_relative(root))
    say("add bones", modifier.add_bones(names, ["Root"] * len(names), transforms))
    say("commit", modifier.commit_skeleton_to_skeletal_mesh())
    bones = [str(n) for n in modifier.get_all_bone_names()]
    check = modifier.get_bone_transform("T_L10", True)
    say("bones", len(bones), "T_L10 at", check.translation, "wanted", links[9])
    carrier_skeleton = carrier.get_editor_property("skeleton")
    say("skeleton", carrier_skeleton.get_path_name())
    EAL.save_loaded_asset(carrier_skeleton)
    return carrier, carrier_skeleton, bones


# ---------------------------------------------------------------------------------------------- geometry
class Buffers:
    def __init__(self):
        self.v, self.n, self.uv, self.t, self.bone = [], [], [], [], []

    def quad(self, corners, normal, uvs, bones):
        """Corners go around counterclockwise seen from outside."""
        base = len(self.v)
        self.v += corners
        self.n += [normal] * 4
        self.uv += uvs
        self.bone += bones
        self.t += [(base, base + 1, base + 2), (base, base + 2, base + 3)]


def rotate(link, side_y, p):
    x, z, dx, dz = link
    return (x + p[0] * dx - p[2] * dz, side_y + p[1], z + p[0] * dz + p[2] * dx)


def turn(link, n):
    return (n[0] * link[2] - n[2] * link[3], n[1], n[0] * link[3] + n[2] * link[2])


def box(b, link, side_y, bone, lo, hi, uv_of, faces):
    """An axis aligned box in link space; uv_of(face, x, y) gives the texture place."""
    (x0, y0, z0), (x1, y1, z1) = lo, hi
    table = {"top": ([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], (0, 0, 1)),
             "bottom": ([(x0, y1, z0), (x1, y1, z0), (x1, y0, z0), (x0, y0, z0)], (0, 0, -1)),
             "front": ([(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)], (1, 0, 0)),
             "back": ([(x0, y1, z0), (x0, y0, z0), (x0, y0, z1), (x0, y1, z1)], (-1, 0, 0)),
             "right": ([(x1, y1, z0), (x0, y1, z0), (x0, y1, z1), (x1, y1, z1)], (0, 1, 0)),
             "left": ([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], (0, -1, 0))}
    for face in faces:
        corners, normal = table[face]
        b.quad([rotate(link, side_y, c) for c in corners], turn(link, normal), [uv_of(face, *c) for c in corners], [bone] * 4)


def sheet_uv(pitch):
    def uv(face, x, y, z):
        v = 0.05 + 0.1 * (x / pitch + 0.5)
        across = (y + HALF_WIDTH) / (2 * HALF_WIDTH)
        if face == "bottom":
            return (0.503 + 0.244 * across, v)
        if face in ("front", "back"):
            v += 0.012 if z > 0 else 0.0
        if face in ("left", "right"):
            across = (0.02 if z > 0 else 0.0) if face == "left" else (0.98 if z > 0 else 1.0)
        return (0.753 + 0.244 * across, v)
    return uv


def horn(b, link, side_y, bone, y):
    """A guide tooth that runs between the wheels."""
    base, tip, half = -HALF_THICK, -HALF_THICK - 7.0, 1.6
    a = [(-4.2, y - half, base), (4.2, y - half, base), (4.2, y + half, base), (-4.2, y + half, base)]
    c = [(-1.4, y - 0.7, tip), (1.4, y - 0.7, tip), (1.4, y + 0.7, tip), (-1.4, y + 0.7, tip)]
    uv = [(0.60, 0.05), (0.62, 0.05), (0.62, 0.07), (0.60, 0.07)]
    for i, normal in enumerate(((0, -0.95, -0.3), (0.93, 0, -0.37), (0, 0.95, -0.3), (-0.93, 0, -0.37))):
        j = (i + 1) % 4
        b.quad([rotate(link, side_y, p) for p in (a[j], a[i], c[i], c[j])], turn(link, normal), uv, [bone] * 4)
    b.quad([rotate(link, side_y, p) for p in (c[3], c[2], c[1], c[0])], turn(link, (0, 0, -1)), uv, [bone] * 4)


def full_links(links, pitch, side_y, first_bone):
    b, uv = Buffers(), sheet_uv(pitch)
    h = pitch * 0.5
    for i, link in enumerate(links):
        bone = first_bone + i
        # Plates end a little short of each other, so the joints can be seen.
        box(b, link, side_y, bone, (-h + 0.25, -HALF_WIDTH + 1.5, -HALF_THICK), (h - 0.25, HALF_WIDTH - 1.5, PLATE_TOP), uv,
            ("top", "bottom", "front", "back", "left", "right"))
        box(b, link, side_y, bone, (-0.15 * pitch, -HALF_WIDTH, PLATE_TOP - 1.2), (0.17 * pitch, HALF_WIDTH, HALF_THICK), uv,
            ("top", "front", "back", "left", "right"))
        for y in (-13.0, 13.0):
            horn(b, link, side_y, bone, y)
    return b


def plain_links(links, pitch, side_y, first_bone):
    b, uv = Buffers(), sheet_uv(pitch)
    h = pitch * 0.5
    for i, link in enumerate(links):
        box(b, link, side_y, first_bone + i, (-h, -HALF_WIDTH, -HALF_THICK), (h, HALF_WIDTH, HALF_THICK), uv,
            ("top", "bottom", "left", "right"))
    return b


def band(links, pitch, side_y, first_bone, stride):
    """One closed belt that bends only at every `stride`th link."""
    b, h = Buffers(), pitch * 0.5
    knots = list(range(0, len(links), stride))
    for k, i in enumerate(knots):
        j = knots[(k + 1) % len(knots)]
        v0, v1 = 0.05, 0.05 + 0.1 * stride
        rim = lambda q, y, z: rotate(links[q], side_y, (-h, y, z))
        bones = [first_bone + i, first_bone + j, first_bone + j, first_bone + i]
        for face, (ya, za), (yb, zb), n, (ua, ub) in (
                ("top", (-HALF_WIDTH, HALF_THICK), (HALF_WIDTH, HALF_THICK), (0, 0, 1), (0.753, 0.997)),
                ("bottom", (HALF_WIDTH, -HALF_THICK), (-HALF_WIDTH, -HALF_THICK), (0, 0, -1), (0.747, 0.503)),
                ("right", (HALF_WIDTH, HALF_THICK), (HALF_WIDTH, -HALF_THICK), (0, 1, 0), (0.98, 0.997)),
                ("left", (-HALF_WIDTH, -HALF_THICK), (-HALF_WIDTH, HALF_THICK), (0, -1, 0), (0.753, 0.77))):
            b.quad([rim(i, ya, za), rim(j, ya, za), rim(j, yb, zb), rim(i, yb, zb)], turn(links[i], n),
                   [(ua, v0), (ua, v1), (ub, v1), (ub, v0)], bones)
    return b


def append(mesh, b, slot, flip):
    buffers = unreal.GeometryScriptSimpleMeshBuffers()
    buffers.vertices = [unreal.Vector(*p) for p in b.v]
    buffers.normals = [unreal.Vector(*p) for p in b.n]
    buffers.uv0 = [unreal.Vector2D(*p) for p in b.uv]
    buffers.triangles = [unreal.IntVector(t[0], t[2], t[1]) if flip else unreal.IntVector(*t) for t in b.t]
    first = unreal.GeometryScript_MeshQueries.get_num_vertex_i_ds(mesh)
    MESHES.append_buffers_to_mesh(mesh, buffers, slot)
    for index, bone in enumerate(b.bone):
        weight = unreal.GeometryScriptBoneWeight()
        weight.bone_index, weight.weight = bone, 1.0
        WEIGHTS.set_vertex_bone_weights(mesh, first + index, [weight])


def is_flipped():
    """Whether the engine wants triangles the other way around than quad() makes them."""
    mesh, b = unreal.DynamicMesh(), Buffers()
    box(b, (0, 0, 1, 0), 0, 0, (-1, -1, -1), (1, 1, 1), lambda *a: (0, 0), ("top", "bottom", "front", "back", "left", "right"))
    buffers = unreal.GeometryScriptSimpleMeshBuffers()
    buffers.vertices = [unreal.Vector(*p) for p in b.v]
    buffers.triangles = [unreal.IntVector(*t) for t in b.t]
    MESHES.append_buffers_to_mesh(mesh, buffers, 0)
    unreal.GeometryScript_Normals.compute_split_normals(mesh, unreal.GeometryScriptSplitNormalsOptions(), unreal.GeometryScriptCalculateNormalsOptions())
    volume = [x for x in unreal.GeometryScript_MeshQueries.get_mesh_volume_area(mesh) if isinstance(x, float)]
    say("test box area, volume", volume)
    return volume[1] < 0


def wheels(carrier, triangles):
    mesh = unreal.DynamicMesh()
    unreal.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh(
        carrier, mesh, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
    for slot in (1, 2):
        unreal.GeometryScript_Materials.delete_triangles_by_material_id(mesh, slot)
    if triangles:
        unreal.GeometryScript_MeshSimplification.apply_simplify_to_triangle_count(
            mesh, triangles, unreal.GeometryScriptSimplifyMeshOptions())
    unreal.GeometryScript_MeshRepair.compact_mesh(mesh)
    say("wheels", mesh.get_triangle_count(), "verts", unreal.GeometryScript_MeshQueries.get_num_vertex_i_ds(mesh))
    return mesh


def make_mesh(carrier, skeleton, bones, links, pitch, material):
    flip = is_flipped()
    say("flip", flip)
    lods = []
    for level, (wheel_triangles, make) in enumerate(((0, full_links), (3000, plain_links), (900, None))):
        mesh = wheels(carrier, wheel_triangles)
        for prefix, side_y, slot in SIDES:
            first_bone = bones.index(prefix + "1")
            part = make(links, pitch, side_y, first_bone) if make else band(links, pitch, side_y, first_bone, 4)
            append(mesh, part, slot, flip)
        say("detail level", level, "triangles", mesh.get_triangle_count())
        lods.append(mesh)
    old = unreal.load_asset(OLD_MESH)
    slots = old.get_editor_property("materials")
    names = [str(s.get_editor_property("material_slot_name")) for s in slots]
    options = unreal.GeometryScriptCreateNewSkeletalMeshAssetOptions()
    options.enable_recompute_normals = False
    options.enable_recompute_tangents = True
    options.materials = {names[0]: slots[0].get_editor_property("material_interface"), names[1]: material, names[2]: material}
    path = OUT + "SK_TigerH1_LiveTracks"
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)
    result = unreal.GeometryScript_NewAssetUtils.create_new_skeletal_mesh_asset_from_mesh_lo_ds(lods, skeleton, path, options)
    new = only(result, unreal.SkeletalMesh)
    say("mesh", new.get_path_name(), [str(s.get_editor_property("material_slot_name")) for s in new.get_editor_property("materials")])
    return new


def make_physics(mesh):
    physics = duplicate(OLD_PHYS, OUT + "Phy_TigerH1_LiveTracks")
    tiger_physics.raise_spheres(physics)
    mesh.set_editor_property("physics_asset", physics)
    EAL.save_loaded_asset(physics)


def set_detail_levels(mesh):
    try:
        infos = mesh.get_editor_property("lod_info")
        say("lod infos", len(infos))
    except Exception as error:
        say("lod_info", error)
    tools = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
    say("lods", tools.get_lod_count(mesh), [n for n in dir(tools) if "lod" in n], [n for n in dir(mesh) if "lod" in n])


def main():
    links, pitch = link_path.links()
    material = make_material()
    carrier, skeleton, bones = make_skeleton(links)
    mesh = make_mesh(carrier, skeleton, bones, links, pitch, material)
    make_physics(mesh)
    set_detail_levels(mesh)
    EAL.save_loaded_asset(mesh)
    EAL.save_loaded_asset(skeleton)
    bounds = mesh.get_bounds()
    say("bounds", bounds.origin, bounds.box_extent)
    say("done")


main()
