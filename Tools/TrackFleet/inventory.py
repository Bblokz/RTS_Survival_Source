"""Lists every tracked vehicle Blueprint with its chassis mesh, and every chassis mesh with its bones, slots, detail levels and
collision. Read only. Writes Saved/TrackFleet/inventory.json."""
import json
import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/TrackFleet/inventory.json"
SUB, LIB = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary
AR = unreal.AssetRegistryHelpers.get_asset_registry()


def vec(v):
    return [round(v.x, 2), round(v.y, 2), round(v.z, 2)]


def path(o):
    return o.get_path_name().split(".")[0] if o else None


def skeletal_components(blueprint):
    seen, rows = set(), []
    for handle in SUB.k2_gather_subobject_data_for_blueprint(blueprint):
        data = SUB.k2_find_subobject_data_from_handle(handle)
        o = LIB.get_object_for_blueprint(data, blueprint)
        name = str(LIB.get_variable_name(data))
        if o is None or name in seen:
            continue
        seen.add(name)
        if isinstance(o, unreal.TrackSuspensionComponent):
            rows.append({"name": name, "suspension": True})
        if not isinstance(o, unreal.SkeletalMeshComponent):
            continue
        anim = o.get_editor_property("anim_class")
        rows.append({"name": name, "mesh": path(o.get_editor_property("skeletal_mesh_asset")), "anim": anim.get_path_name() if anim else None,
                     "mode": str(o.get_editor_property("animation_mode")).split(".")[-1].split(":")[0],
                     "materials": [path(m) for m in o.get_editor_property("override_materials")],
                     "physics": path(o.get_editor_property("physics_asset_override")), "scale": vec(o.get_editor_property("relative_scale3d")),
                     "root": bool(LIB.is_root_component(data))})
    return rows


def mesh_facts(mesh):
    tools = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
    modifier = unreal.SkeletonModifier()
    modifier.set_skeletal_mesh(mesh)
    bones = {}
    for name in modifier.get_all_bone_names():
        t = modifier.get_bone_transform(name, True)
        bones[str(name)] = {"at": vec(t.translation), "rot": vec(unreal.Vector(t.rotation.rotator().roll, t.rotation.rotator().pitch, t.rotation.rotator().yaw)),
                            "parent": str(modifier.get_parent_name(name))}
    physics = mesh.get_editor_property("physics_asset")
    bodies = []
    if physics:
        for number in range(0, 60):
            body = unreal.load_object(None, "%s:SkeletalBodySetup_%d" % (physics.get_path_name(), number))
            if body:
                g = body.get_editor_property("agg_geom")
                bodies.append({"object": number, "bone": str(body.get_editor_property("bone_name")),
                               "spheres": [[str(s.get_editor_property("name")), vec(s.get_editor_property("center")), round(s.get_editor_property("radius"), 2)] for s in g.get_editor_property("sphere_elems")],
                               "boxes": len(g.get_editor_property("box_elems")), "capsules": len(g.get_editor_property("sphyl_elems")), "hulls": len(g.get_editor_property("convex_elems"))})
    b = mesh.get_bounds()
    levels = tools.get_lod_count(mesh)
    return {"skeleton": path(mesh.get_editor_property("skeleton")), "physics": path(physics), "bodies": bodies, "bones": bones,
            "slots": [[str(s.get_editor_property("material_slot_name")), path(s.get_editor_property("material_interface"))] for s in mesh.get_editor_property("materials")],
            "lods": levels, "verts": [tools.get_num_verts(mesh, i) for i in range(levels)],
            "screen": [round(i.get_editor_property("screen_size").default, 3) for i in mesh.get_editor_property("lod_info")],
            "origin": vec(b.origin), "extent": vec(b.box_extent), "sockets": [str(mesh.get_socket_by_index(i).get_editor_property("socket_name")) for i in range(mesh.num_sockets())]}


def main():
    names = AR.get_derived_class_names([unreal.TopLevelAssetPath("/Script/RTS_Survival", "TrackedTankMaster")], set())
    names = [n for n in (names or []) if str(n.package_name).startswith("/Game")]
    print("ZZ classes", len(names))
    vehicles, meshes, errors = {}, {}, []
    for n in sorted(names, key=lambda n: str(n.package_name)):
        p = str(n.package_name)
        try:
            blueprint = unreal.load_asset(p)
            parent = unreal.BlueprintEditorLibrary.get_blueprint_parent_class(blueprint) if hasattr(unreal.BlueprintEditorLibrary, "get_blueprint_parent_class") else None
            parent = parent or unreal.EditorAssetLibrary.find_asset_data(p).get_tag_value("ParentClass")
            vehicles[p] = {"parent": parent.get_path_name() if hasattr(parent, "get_path_name") else str(parent), "components": skeletal_components(blueprint)}
        except Exception as error:
            errors.append([p, str(error)])
    for v in vehicles.values():
        for c in v["components"]:
            m = c.get("mesh")
            if m and m not in meshes:
                try:
                    meshes[m] = mesh_facts(unreal.load_asset(m))
                except Exception as error:
                    errors.append([m, str(error)])
                    meshes[m] = None
    json.dump({"vehicles": vehicles, "meshes": meshes, "errors": errors}, open(OUT, "w"), indent=1)
    print("ZZ vehicles", len(vehicles), "meshes", len(meshes), "errors", len(errors), errors[:4])


main()
