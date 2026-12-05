"""Read-only dump for the Radix Fuel Injection field kit (Docs/Units/FieldKit_RadixFuelInjection.md).

Lists, without saving anything:
  - every eligible vehicle Blueprint and every Blueprint that derives from one (found through the asset registry's
    parent-class tags, so variants with other names show up): parent chain, Niagara components with their system,
    ability components with their settings, movement components and the mesh's anim class;
  - the Niagara systems used by those components plus their package dependencies (materials, textures, collections);
  - the Light Forge Fuel Expansion's research components and the slots they take;
  - Buttons_DataTableb: the custom-type keys of IdApplyBehaviour and IdResearchTechnology.

Throwaway headless editor (never the shared one), under the DebugGame lock:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -nullrhi
    -ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall
    -ExecutePythonScript=D:/UE5Projects/RTS_Survival/Source/Tools/FieldKits/dump_radix_fuel_hosts.py
    -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding
Output: Saved/FieldKits/radix_fuel_hosts.json
"""
import json
import os
import traceback

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/FieldKits/radix_fuel_hosts.json"
VEH = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle"
ROOTS = [
    VEH + "/Ger_Light/PanzerII/Ger_Vehicle_PanzerII_F",
    VEH + "/Ger_Light/PanzerII/Ger_Vehicle_PanzerII_HFire",
    VEH + "/Ger_ArmoredCar/Puma/Ger_ArmoredCar_Puma",
    VEH + "/Ger_ArmoredCar/Puma/Ger_ArmoredCar_FlamePuma",
    VEH + "/Ger_Medium/PanzerIII/Ger_Vehicle_PanzerIII_J",
    VEH + "/Ger_Medium/PanzerIII/Ger_Vehicle_PanzerIII_J_Commander",
]
FUEL_EXPANSION = ("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Forge/RadixFuel/"
                  "Ger_Bxp_LFactoryFuelExpansion")
BUTTONS = "/Game/RTS_Survival/Blueprints/GameUI/ActionUI/Data/Buttons_DataTableb"
ABILITY_PROPERTIES = ["BehaviourAbilitySettings", "PreferredAbilityIndex", "TechAbilitySettingsPerFaction",
                      "AbilitySettings", "Settings"]


def log(message):
    unreal.log("RADIXFUEL_DUMP " + message)


def gather(blueprint):
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    library = unreal.SubobjectDataBlueprintFunctionLibrary
    result = []
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
        data = library.get_data(handle)
        template = library.get_object(data)
        if template is not None:
            result.append((str(library.get_variable_name(data)), template, bool(library.is_inherited_component(data))))
    return result


def safe_property(obj, name):
    try:
        return obj.get_editor_property(name)
    except Exception:  # noqa: BLE001 - optional property
        return None


def describe_component(name, template, inherited):
    entry = {"name": name, "class": template.get_class().get_name(), "inherited": inherited}
    if isinstance(template, unreal.NiagaraComponent):
        asset = template.get_asset()
        entry["niagara"] = asset.get_path_name() if asset else None
        entry["auto_activate"] = bool(safe_property(template, "auto_activate"))
        attach = safe_property(template, "attach_parent")
        entry["attach_socket"] = str(safe_property(template, "attach_socket_name"))
        entry["attach_parent"] = attach.get_name() if attach else None
    if isinstance(template, unreal.SkeletalMeshComponent):
        anim = safe_property(template, "anim_class")
        mesh = safe_property(template, "skeletal_mesh_asset") or safe_property(template, "skeletal_mesh")
        entry["anim_class"] = anim.get_path_name() if anim else None
        entry["mesh"] = mesh.get_path_name() if mesh else None
    for prop in ABILITY_PROPERTIES:
        value = safe_property(template, prop)
        if value is not None:
            try:
                entry[prop] = value.export_text()
            except Exception:  # noqa: BLE001 - not a struct
                entry[prop] = str(value)
    return entry


def parent_chain(blueprint):
    chain = []
    generated = unreal.BlueprintEditorLibrary.generated_class(blueprint)
    cls = generated
    for _ in range(12):
        cls = unreal.SystemLibrary.get_super_class(cls) if hasattr(unreal.SystemLibrary, "get_super_class") else None
        if cls is None:
            break
        chain.append(cls.get_path_name())
    if not chain:
        parent = safe_property(blueprint, "parent_class")
        if parent:
            chain.append(parent.get_path_name())
    return chain


def derived_blueprints(root_paths):
    """All Blueprint assets whose parent class chain contains one of the roots (asset registry ParentClass tags)."""
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    blueprint_class = unreal.TopLevelAssetPath("/Script/Engine", "Blueprint")
    assets = registry.get_assets_by_class(blueprint_class, True)
    parent_of = {}
    for asset in assets:
        package = str(asset.package_name)
        if not package.startswith("/Game/RTS_Survival/Blueprints/GroundVehicles"):
            continue
        tag = asset.get_tag_value("ParentClass")
        if tag:
            parent_of[package] = tag
    wanted = {path: path for path in root_paths}
    changed = True
    while changed:
        changed = False
        for package, parent_tag in parent_of.items():
            if package in wanted:
                continue
            for known in list(wanted):
                name = known.split("/")[-1]
                if f"{known}.{name}_C" in parent_tag:
                    wanted[package] = wanted[known]
                    changed = True
                    break
    return wanted


def dependencies(path):
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    options = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True,
                                                    include_hard_package_references=True)
    return [str(d) for d in (registry.get_dependencies(path.split(".")[0], options) or [])]


def main():
    report = {"vehicles": {}, "niagara": {}, "fuel_expansion": [], "buttons": {}}
    hosts = derived_blueprints(ROOTS)
    log(f"hosts {len(hosts)}")
    niagara_systems = set()
    for package, root in sorted(hosts.items()):
        blueprint = unreal.load_asset(package)
        if blueprint is None:
            continue
        components = [describe_component(n, t, i) for n, t, i in gather(blueprint)]
        for component in components:
            if component.get("niagara"):
                niagara_systems.add(component["niagara"])
        report["vehicles"][package] = {"root": root, "parents": parent_chain(blueprint), "components": components}
    for system in sorted(niagara_systems):
        report["niagara"][system] = dependencies(system)
    expansion = unreal.load_asset(FUEL_EXPANSION)
    for name, template, inherited in gather(expansion):
        if template.get_class().get_name() in ("ResearchTechnologyAbilityComp",):
            report["fuel_expansion"].append(describe_component(name, template, inherited))
    table = unreal.load_asset(BUTTONS)
    rows = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    for row in rows:
        if row["Name"] in ("IdApplyBehaviour", "IdResearchTechnology"):
            mapping = row.get("CustomTypeMapping", {})
            report["buttons"][row["Name"]] = {key: value[:240] for key, value in mapping.items()}
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", encoding="utf-8") as handle:
        json.dump(report, handle, indent=1)
    log("RESULT PASS " + OUT)


try:
    main()
except Exception:  # noqa: BLE001 - report and quit
    unreal.log_error("RADIXFUEL_DUMP RESULT FAIL " + traceback.format_exc())
finally:
    unreal.SystemLibrary.quit_editor()
