"""Headless, read only: which armed building expansions (pits, bunkers, towers) get a veterancy camo at level 3.

Reads every building expansion blueprint's component templates and those of its child actor classes (the turrets),
collects the meshes of the child actors (the guns) and checks each slot material against DA_VeterancyCamo: a slot
swaps when its material has an entry with a plain material or lists that mesh in MarkedMaterialPerMesh.
Writes Saved/TeamWeaponCamo/defense_camo_coverage.json. Saves nothing.
"""
import json
import traceback

import unreal

ROOT = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions"
DA = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/VeterancyCamo/DA_VeterancyCamo"
OUT = "D:/UE5Projects/RTS_Survival/Saved/TeamWeaponCamo/defense_camo_coverage.json"


def swap_table():
    table = {}
    for swap in unreal.load_asset(DA).get_editor_property("m_swaps"):
        camo = swap.get_editor_property("camo_material")
        if camo is None:
            continue
        plain = swap.get_editor_property("plain_veterancy_material")
        marked = {k.get_path_name() for k in dict(swap.get_editor_property("marked_material_per_mesh")) if k}
        table[camo.get_path_name()] = (plain is not None, marked)
    return table


def component_templates(blueprint_class):
    """Every component template of a blueprint class, inherited ones included (no spawning: headless has no viewport)."""
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    blueprint = unreal.load_asset(blueprint_class.get_path_name().rsplit(".", 1)[0])
    if not isinstance(blueprint, unreal.Blueprint):
        return []
    templates = []
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
        data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
        # Inherited components (the turret's gun mesh) show the blueprint's own mesh only through this call.
        template = unreal.SubobjectDataBlueprintFunctionLibrary.get_object_for_blueprint(data, blueprint)
        if isinstance(template, unreal.ActorComponent):
            templates.append(template)
    return templates


def mesh_slots(templates):
    rows = []
    for component in templates:
        mesh = None
        if isinstance(component, unreal.SkeletalMeshComponent):
            mesh = component.get_editor_property("skeletal_mesh_asset")
        elif isinstance(component, unreal.StaticMeshComponent):
            mesh = component.get_editor_property("static_mesh")
        if mesh is None or not component.get_editor_property("visible"):
            continue
        overrides = list(component.get_editor_property("override_materials"))
        if isinstance(mesh, unreal.SkeletalMesh):
            base = [s.material_interface for s in mesh.get_editor_property("materials")]
        else:
            base = [s.material_interface for s in mesh.get_editor_property("static_materials")]
        for index, material in enumerate(base):
            if index < len(overrides) and overrides[index]:
                material = overrides[index]
            rows.append((mesh.get_path_name(), material.get_path_name() if material else None))
    return rows


def child_classes(templates):
    return [c.get_editor_property("child_actor_class") for c in templates
            if isinstance(c, unreal.ChildActorComponent) and c.get_editor_property("child_actor_class")]


def bxp_classes():
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    classes = []
    for data in registry.get_assets_by_path(ROOT, recursive=True):
        if str(data.asset_class_path.asset_name) != "Blueprint":
            continue
        blueprint = data.get_asset()
        generated = blueprint.generated_class() if blueprint else None
        if generated and unreal.MathLibrary.class_is_child_of(generated, unreal.BuildingExpansion):
            classes.append((str(data.package_name), generated))
    return classes


def run():
    table = swap_table()

    def covered(mesh, material):
        plain, marked = table.get(material, (False, set()))
        return bool(plain or mesh in marked)

    report = {}
    for package, generated in bxp_classes():
        try:
            templates = component_templates(generated)
            guns, children, queue = [], [], child_classes(templates)
            while queue:
                child = queue.pop()
                children.append(child.get_name())
                child_templates = component_templates(child)
                queue.extend(child_classes(child_templates))
                guns += [{"actor": child.get_name(), "mesh": m, "material": mat, "swaps": covered(m, mat),
                          "has_entry": mat in table} for m, mat in mesh_slots(child_templates)]
            own = [{"mesh": m, "material": mat, "swaps": covered(m, mat)} for m, mat in mesh_slots(templates)]
            report[package] = {"children": children, "guns": guns, "own": own}
        except Exception:
            report[package] = {"error": traceback.format_exc()[-400:]}
    with open(OUT, "w") as handle:
        json.dump(report, handle, indent=1)
    unreal.log("TWCAMO coverage %d BXPs written to %s" % (len(report), OUT))


try:
    run()
except Exception:
    unreal.log_error("TWCAMO coverage failed: %s" % traceback.format_exc())
finally:
    unreal.SystemLibrary.quit_editor()
