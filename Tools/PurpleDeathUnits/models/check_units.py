"""Reads the saved unit meshes back and compares them with Meshes/<Unit>.json and the agreement. Changes nothing. Run by run_ue.sh; PDU_UNITS=Crawler,Ram."""
import re
import sys

import unreal

sys.dont_write_bytecode = True
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathUnits/models")
from unit_common import *

eal, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
subsystem = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
queries, weights_of = unreal.GeometryScript_MeshQueries, unreal.GeometryScript_BoneWeights
bad = []


def check(ok, what):
    if not ok:
        bad.append(what)
        print("PDU BAD", what)
    return ok


def pick(result, kind):
    return next(x for x in result if isinstance(x, kind))


def level_mesh(mesh, level, kind):
    lod = unreal.GeometryScriptMeshReadLOD()
    lod.lod_type, lod.lod_index = kind, level
    target = unreal.DynamicMesh()
    unreal.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh(mesh, target, unreal.GeometryScriptCopyMeshFromAssetOptions(), lod)
    return target


def one(result, kind):
    return pick(result, kind) if isinstance(result, tuple) else result


def facing(mesh, t):
    """Corners of a triangle and the cross product of its sides."""
    i = one(queries.get_triangle_indices(mesh, t), unreal.IntVector)
    a, b, c = (one(queries.get_vertex_position(mesh, v), unreal.Vector) for v in (i.x, i.y, i.z))
    return (a, b, c), (b - a).cross(c - a)


def folds(level):
    """Share of the faces that already oppose their smoothed normals in the source: the insides of tight folds. Not a fault of the import."""
    against = 0
    for t in level["t"]:
        a, b, c = (level["p"][i] for i in t)
        u, v = [q - r for q, r in zip(b, a)], [q - r for q, r in zip(c, a)]
        face = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
        against += sum(f * sum(level["n"][i][k] for i in t) for k, f in enumerate(face)) < 0
    return min(against, len(level["t"]) - against) / len(level["t"])


def still(name):
    """The pod: a static mesh with the same levels, colours and place."""
    d, path = record(name), asset(name, "SM")
    mesh = unreal.load_asset(path)
    if not check(isinstance(mesh, unreal.StaticMesh), path):
        return
    editor = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    have, want = [mesh.get_num_triangles(k) for k in range(editor.get_lod_count(mesh))], [len(q["t"]) for q in d["lods"]]
    check(len(have) == len(want) and all(abs(a - b) <= max(4, .01 * b) for a, b in zip(have, want)), "%s triangles %s, not %s" % (name, have, want))
    sizes = [round(q, 3) for q in editor.get_lod_screen_sizes(mesh)]
    check(all(abs(a - b) < .002 for a, b in zip(sizes, SCREEN[name])), "%s screen sizes %s" % (name, sizes))
    box = mesh.get_bounding_box()
    for k, axis in enumerate("xyz"):
        low, high = (f(p[k] for p in d["lods"][0]["p"]) for f in (min, max))
        check(abs(getattr(box.min, axis) - low) < .2 and abs(getattr(box.max, axis) - high) < .2, "%s size along %s" % (name, axis))
    got = unreal.DynamicMesh()
    unreal.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(mesh, got, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
    normals = {tuple(round(a, 1) for a in p): n for p, n in zip(d["lods"][0]["p"], d["lods"][0]["n"])}
    turned = seen = 0
    for t in range(0, queries.get_num_triangle_i_ds(got), 3):
        points, face = facing(got, t)
        n = [sum(q) for q in zip(*[normals.get((round(p.x, 1), round(p.y, 1), round(p.z, 1)), (0, 0, 0)) for p in points])]
        if any(n):
            seen, turned = seen + 1, turned + (FACE_SIGN * (face.x * n[0] + face.y * n[1] + face.z * n[2]) < 0)
    check(seen > 100 and turned <= .05 * seen, "%s: %d of %d faces look inwards" % (name, turned, seen))
    colours = pick(unreal.GeometryScript_VertexColors.get_mesh_per_vertex_colors(got, True), unreal.GeometryScriptColorList)
    rows = unreal.GeometryScript_List.convert_color_list_to_array(colours)
    mean = [round(sum(getattr(c, k) for c in rows) / max(1, len(rows)), 3) for k in "rgba"]
    wish = [round(sum(c[k] for c in d["lods"][0]["c"]) / len(d["lods"][0]["c"]), 3) for k in range(4)]
    check(max(abs(a - b) for a, b in zip(mean, wish)) < .06, "%s vertex colours %s, not %s" % (name, mean, wish))
    slots = {str(m.material_slot_name): m.material_interface for m in mesh.static_materials}
    check(sorted(slots) == sorted(d["slots"]) and all(m and m.get_path_name().split(".")[0] == asset(name, "MI") + "_" + s for s, m in slots.items()), "%s slots %s" % (name, slots))
    print("PDU still", name, have, "screen", sizes, "colours", mean, wish, "inwards", turned, "of", seen, "size", box.min, box.max)


def unit(name):
    d, path = record(name), asset(name, "SK")
    mesh = unreal.load_asset(path)
    if not check(isinstance(mesh, unreal.SkeletalMesh), path):
        return
    # bones
    m = unreal.SkeletonModifier()
    m.set_skeletal_mesh(mesh)
    names = [str(b) for b in m.get_all_bone_names()]
    check(names == [b["name"] for b in d["bones"]], "%s bone names %s" % (name, names))
    for b in d["bones"]:
        t = m.get_bone_transform(b["name"], True)
        p, q = t.translation, t.rotation.rotator()
        check(max(abs(p.x - b["at"][0]), abs(p.y - b["at"][1]), abs(p.z - b["at"][2])) < .02, "%s place of %s: %s" % (name, b["name"], p))
        if "turn" in b:
            r = t.rotation
            check(abs(abs(sum(x * y for x, y in zip((r.x, r.y, r.z, r.w), b["turn"]))) - 1) < 1e-4, "%s turn of %s" % (name, b["name"]))
        else:
            check(max(abs(q.pitch), abs(q.yaw), abs(q.roll)) < .01, "%s turn of %s" % (name, b["name"]))
        check(str(m.get_parent_name(b["name"])) == (b["parent"] or "None"), "%s parent of %s: %s" % (name, b["name"], m.get_parent_name(b["name"])))
        if b["name"].endswith("_tip"):
            check(abs(p.z) < .05, "%s tip %s at %.2f" % (name, b["name"], p.z))
    first = "spine_01" if "worm" in d else "body"
    if "leader" in d:                                                             # against the man himself, not against our own notes
        man = unreal.SkeletonModifier()
        man.set_skeletal_mesh(unreal.load_asset(d["leader"]))
        theirs = [str(b) for b in man.get_all_bone_names()]
        off = turn = 0.0
        for b in names:
            if check(b in theirs, "%s: the soldier has no bone %s" % (name, b)):
                p, q = m.get_bone_transform(b, True), man.get_bone_transform(b, True)
                off = max(off, (p.translation - q.translation).length())
                turn = max(turn, 1 - abs(sum(getattr(p.rotation, k) * getattr(q.rotation, k) for k in "xyzw")))
        check(off < .02 and turn < 1e-4, "%s stands %.3f cm, %.6f off the soldier" % (name, off, turn))
        print("PDU leader", name, d["leader"], "bones", len(names), "of", len(theirs), "off by cm", round(off, 4), "turn", round(turn, 7))
    check(name in TURRETS or "leader" in d or len(names) == 1 or [b["name"] for b in d["bones"] if b["parent"] == "root"] == [first], "%s: %s is not the only child of root" % (name, first))
    if "worm" in d:
        spine = [b for b in d["bones"] if re.fullmatch(r"spine_\d\d|head", b["name"])]
        steps = [[q - p for p, q in zip(a["at"], b["at"])] for a, b in zip(spine[:-1], spine[1:])]
        check([b["name"] for b in spine] == ["spine_%02d" % (k + 1) for k in range(len(spine) - 1)] + ["head"] and all(b["parent"] == a["name"] for a, b in zip(spine[:-1], spine[1:])), name + " order of the spine")
        check(all(abs(s[0] - d["worm"]["bone_cm"]) < .02 and abs(s[1]) < .02 and abs(s[2]) < .02 for s in steps), name + " spine bones are not equal and straight")
    if name not in TURRETS and "leader" not in d:
        for n in names:
            check(n in ("root", "body", "head", "swell") or re.fullmatch(r"spine_\d\d|stylet|leg_\d\d_(a|b|c|tip)|cilia_[lr]_\d\d|jaw_\w+|tail_\d\d|arm_\d\d_\w+|claw_\d\d(_\d)?|neck_\d\d|lobe_\d\d", n), "%s bone name %s" % (name, n))
    for leg in d["legs"]:
        check(leg["spare"] >= .25, "%s %s spare %.2f" % (name, leg["bones"][0], leg["spare"]))
    # levels: triangles, skin, colours
    check(subsystem.get_lod_count(mesh) == len(d["lods"]), name + " number of levels")
    numbers = []
    for k, want in enumerate(d["lods"]):
        got = level_mesh(mesh, k, unreal.GeometryScriptLODType.RENDER_DATA)
        n, count = queries.get_num_vertex_i_ds(got), queries.get_num_triangle_i_ds(got)
        numbers.append((count, subsystem.get_num_verts(mesh, k)))
        check(abs(count - len(want["t"])) <= max(4, .01 * len(want["t"])), "%s level %d has %d triangles, not %d" % (name, k, count, len(want["t"])))
        where = {}
        for v, p in enumerate(want["p"]):
            where.setdefault(tuple(round(a, 1) for a in p), []).append(v)
        lost = wrong = many = 0
        used = set()
        source = level_mesh(mesh, k, unreal.GeometryScriptLODType.SOURCE_MODEL)      # the render data numbers bones per section, the source by the skeleton
        n_source = queries.get_num_vertex_i_ds(source)
        if k == 0:
            print("PDU raw weights", [type(q).__name__ for q in weights_of.get_vertex_bone_weights(source, 0)], [(w.bone_index, round(w.weight, 3)) for w in pick(weights_of.get_vertex_bone_weights(source, 0), (list, unreal.Array))])
        for v in range(0, n_source, 1 if n_source < 1500 else 3):
            p = queries.get_vertex_position(source, v)
            p = pick(p, unreal.Vector) if isinstance(p, tuple) else p
            row = pick(weights_of.get_vertex_bone_weights(source, v), (list, unreal.Array))
            have = {w.bone_index: w.weight for w in row if w.weight > .001}
            used |= set(have)
            many = max(many, len(have))
            same = where.get((round(p.x, 1), round(p.y, 1), round(p.z, 1)))
            if not same:
                lost += 1
                continue
            wrong += not any(all(abs(have.get(b, 0) - dict(map(tuple, want["w"][s])).get(b, 0)) < .02 for b in set(have) | {b for b, _ in want["w"][s]}) for s in same)
        check(many <= 4, "%s level %d: %d bones on a vertex" % (name, k, many))
        check(wrong <= .01 * n_source, "%s level %d: %d wrong weights" % (name, k, wrong))
        check(lost <= .01 * n_source, "%s level %d: %d vertices not found" % (name, k, lost))
        idle = sorted(names[b] for b in {i for i, q in enumerate(names) if re.search(r"^leg_\d\d_[abc]$|^head$|^body$|^spine_\d\d$", q)} - used)
        if k < 3 and "leader" not in d:
            check(not idle, "%s level %d: no skin on %s" % (name, k, idle))
        print("PDU level", name, k, "triangles", count, "vertices", n, "bones a vertex", many, "wrong weights", wrong, "not matched", lost, "leg bones without skin", idle)
        turned = seen = 0                                                         # faces must look the way of their normals
        for t in range(0, count, 7):
            corners, face = facing(got, t)
            n_sum = [0.0] * 3
            for p in corners:
                for s_ in where.get((round(p.x, 1), round(p.y, 1), round(p.z, 1)), ())[:1]:
                    n_sum = [q + r for q, r in zip(n_sum, want["n"][s_])]
            if any(n_sum):
                seen += 1
                turned += FACE_SIGN * (face.x * n_sum[0] + face.y * n_sum[1] + face.z * n_sum[2]) < 0
        own = folds(want)
        check(seen and turned <= (.05 + own) * seen, "%s level %d: %d of %d faces look inwards" % (name, k, turned, seen))
        print("PDU faces", name, k, "looked at", seen, "inwards", turned, "folds in the source %.3f" % own)
        if k == 0:
            colours = pick(unreal.GeometryScript_VertexColors.get_mesh_per_vertex_colors(got, True), unreal.GeometryScriptColorList)
            have = [c for c in unreal.GeometryScript_List.convert_color_list_to_array(colours)]
            mean = lambda rows: [round(sum(r[i] for r in rows) / len(rows), 3) for i in range(4)]
            a, b = mean([(c.r, c.g, c.b, c.a) for c in have]), mean(want["c"])
            print("PDU colours", name, "in the mesh", a, "wanted", b)
            check(len(have) and max(abs(x - y) for x, y in zip(a, b)) < .06, name + " vertex colours")
    box = mesh.get_bounds()
    low = min(p[2] for p in d["lods"][0]["p"])
    print("PDU bounds", name, box.origin, box.box_extent, "lowest point", round(low, 2))
    if name in ROOM:                                                              # skin of all levels (the far ones stand out a little) plus the room
        skin = [(min(p[i] for q in d["lods"] for p in q["p"]), max(p[i] for q in d["lods"] for p in q["p"])) for i in range(3)]
        more, less = (mesh.get_editor_property(k) for k in ("positive_bounds_extension", "negative_bounds_extension"))
        have = [(c - e, c + e) for c, e in zip(box.origin.to_tuple(), box.box_extent.to_tuple())]
        off = max(max(abs(h[0] - (s[0] - n)), abs(h[1] - (s[1] + m))) for h, s, m, n in zip(have, skin, *ROOM[name]))
        print("PDU room", name, "above", more.to_tuple(), "below", less.to_tuple(), "bounds", [tuple(round(q, 1) for q in h) for h in have], "off by", round(off, 2))
        check(more.to_tuple() == ROOM[name][0] and less.to_tuple() == ROOM[name][1] and off < .5, name + " room")
    # slots and materials
    slots = {str(s.material_slot_name): s.material_interface for s in mesh.materials}
    check(sorted(slots) == sorted(d["slots"]), "%s slots %s" % (name, sorted(slots)))
    for slot, mi in slots.items():
        want = material(d.get("materials_of", name), slot)
        check(mi and mi.get_path_name().split(".")[0] == want, "%s slot %s has %s" % (name, slot, mi and mi.get_path_name()))
        if not mi:
            continue
        base = mi.get_base_material()
        check(slot == "Hidden" or base.get_editor_property("used_with_skeletal_mesh"), "%s: %s is not for meshes with bones" % (name, base.get_name()))
        if slot == "Armour":
            check(all(mel.get_material_instance_texture_parameter_value(mi, k).get_path_name().split(".")[0] == v for k, v in ARMOUR[1].items()) and mi.get_editor_property("parent").get_path_name().split(".")[0] == ARMOUR[0], "paint of the tank")
        if slot in ("Glass", "Plate"):
            check(mel.get_material_instance_static_switch_parameter_value(mi, "Skinned"), "%s %s: Skinned is off" % (name, slot))
        if slot == "Vein":
            size = mel.get_material_instance_scalar_parameter_value(mi, "LineRadius")
            check(base.get_name() == "M_PD_GlassVein" and abs(size - d["line_radius_cm"]) < .01, "%s lines: %s %s" % (name, base.get_name(), size))
        if slot in ("Vein", "Plate"):
            want = RED["numbers"] if slot == "Vein" else BLACK.get(name, dict(Shimmer=.44))
            have = {k: mel.get_material_instance_scalar_parameter_value(mi, k) for k in want}
            for k, v in (RED["vectors"] if slot == "Vein" else {}).items():
                c = mel.get_material_instance_vector_parameter_value(mi, k)
                have[k], want = (c.r, c.g, c.b), dict(want, **{k: v})
            print("PDU colour", name, slot, have)
            check(all(abs(x - y) < 1e-3 for k in want for x, y in zip(*(q if isinstance(q, tuple) else (q,) for q in (have[k], want[k])))), "%s %s colours %s" % (name, slot, have))
        if slot == "Glass":
            c = mel.get_material_instance_vector_parameter_value(mi, "HeadCentre")
            check(max(abs(x - y) for x, y in zip((c.r, c.g, c.b), d["head"]["centre_cm"])) < .1, name + " HeadCentre")
            check(base.get_name() == ("M_PD_PodGlass" if d.get("pods") else "M_PDG_SpecimenGlass"), "%s glass is %s" % (name, base.get_name()))
        if slot == "Flesh" and "like" not in d:                                   # those take the settings of an existing skin
            pale = mel.get_material_instance_scalar_parameter_value(mi, "BoneFromAlpha")
            check(pale == (1 if name in PALE else 0), "%s BoneFromAlpha %s" % (name, pale))
            if name in PALE:
                mask = mel.get_material_instance_texture_parameter_value(mi, "MaskMap")
                print("PDU pale", name, mask.get_name(), "no alpha:", mask.get_editor_property("compression_no_alpha"))
                check(not mask.get_editor_property("compression_no_alpha"), name + " mask lost its alpha")
        print("PDU slot", name, slot, mi.get_name(), base.get_name())
    # sockets
    found = {}
    for k in range(mesh.num_sockets()):
        s = mesh.get_socket_by_index(k)
        found[str(s.socket_name)] = s
    check(sorted(found) == sorted(s["name"] for s in d["sockets"]), "%s sockets %s" % (name, sorted(found)))
    for s in d["sockets"]:
        if s["name"] in found:
            at = d["bones"][names.index(s["bone"])]["at"]
            p = found[s["name"]].relative_location
            check(str(found[s["name"]].bone_name) == s["bone"] and max(abs(a + b - c) for a, b, c in zip(at, (p.x, p.y, p.z), s["at"])) < .05, "%s socket %s" % (name, s["name"]))
    # bodies
    body = mesh.get_editor_property("physics_asset")
    if name not in BODIES:
        check(not body, name + " has a physics asset")
    elif check(body and body.get_path_name().split(".")[0] == asset(name, "PHYS"), name + " physics asset"):
        have = {}
        for k in range(40):
            b = unreal.find_object(None, body.get_path_name() + ":SkeletalBodySetup_%d" % k)
            if b:
                have[str(b.get_editor_property("bone_name"))] = b.get_editor_property("agg_geom").export_text()
        check(sorted(have) == sorted(BODIES[name]), "%s bodies %s" % (name, sorted(have)))
        for bone, shapes in BODIES[name].items():
            check(have.get(bone, "").count("Radius=") == len(shapes.get("spheres", ())) + len(shapes.get("capsules", ())), "%s shapes on %s: %s" % (name, bone, have.get(bone)))
        print("PDU bodies", name, {k: v.count("Radius=") for k, v in have.items()})
    check(mesh.get_editor_property("skeleton").get_path_name().split(".")[0] == asset(name, "SKEL"), name + " skeleton")
    sizes = [round(i.get_editor_property("screen_size").get_editor_property("default"), 3) for i in mesh.get_editor_property("lod_info")]
    check(all(abs(a - b) < .002 for a, b in zip(sizes, SCREEN[name])), "%s screen sizes %s" % (name, sizes))
    for left in ("SEED", "STAND"):
        check(not eal.does_asset_exist(asset(name, left)), "%s %s was left behind" % (name, left))
    print("PDU unit", name, "levels", numbers, "bones", len(names), "sockets", sorted(found), "screen", sizes)


def face_sign():
    """+1 when get_tri_face_normal points outward on a mesh that is known to be right (the engine's ball)."""
    ball = unreal.DynamicMesh()
    unreal.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(unreal.load_asset("/Engine/BasicShapes/Sphere"), ball, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
    total = sum(face.dot(corners[0]) for corners, face in (facing(ball, t) for t in range(0, queries.get_num_triangle_i_ds(ball), 9)))
    print("PDU ball", round(total, 1))
    return 1 if total > 0 else -1


FACE_SIGN = face_sign()
for n in UNITS:
    (still if record(n).get("static") else unit)(n)
print("PDU_DONE bad=%d %s" % (len(bad), bad))
