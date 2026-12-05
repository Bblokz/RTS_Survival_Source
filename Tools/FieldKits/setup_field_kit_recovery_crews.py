"""Builds the Recovery Crews field kit (Docs/Units/FieldKit_RecoveryCrews.md). Idempotent; run again after a failure.
Needs the C++ of 2026-12-03 (Tech_FieldKit_RecoveryCrews, UTE_RecoveryCrewKit, URecoveryCrewComponent,
UHealthComponent::bIsInvulnerable, USelectionComponent::bNeverSelectable, URTSComponent::bSkipTechnologyUpgrades,
ERTSRadiusType::FullCircle_RecoveryCrewYard).

Steps (setup_field_kit_recovery_crews.py [step ...], default all):
  crew      Ger_Inf_RecoveryCrewman (child of Ger_Inf_Scavenger: invulnerable, never selectable, not in the game
            state) and Squad_Ger_RecoveryCrew (child of Squad_Ger_Scavengers: 3 crewmen, skips technologies)
  effect    TEBP_Ger_FieldKitRecoveryCrews (child of UTE_RecoveryCrewKit)
  material  M_RecoveryCrewYardRadius, the ground disc shown while a factory with a crew is selected
  buttons   research row (title, text, icon) in Buttons_DataTableb
  research  research slot on the Medium Tank Factory's Schuerzen Rack, both German factions
  techmap   Tech_FieldKit_RecoveryCrews -> TEBP in RTS_BP_PlayerController GetPlayerTechs
The disc's material mapping (FullCircle_RecoveryCrewYard) is in Config/DefaultGame.ini, edited by hand.
Run with run_setup_field_kit_recovery_crews.sh (throwaway headless DebugGame editor, holds the agent locks).
Grep FIELDKIT_SETUP in the log. A save fails while another editor holds the package (FIELDKIT_SETUP_FAIL).
"""
import json
import sys
import traceback

import unreal

KIT_TECH = "Tech_FieldKit_RecoveryCrews"
SCAVENGERS = "/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/Scavengers"
CREW_FOLDER = "/Game/RTS_Survival/Blueprints/Squads/Ger/FieldKits/RecoveryCrew"
CREWMAN = CREW_FOLDER + "/Ger_Inf_RecoveryCrewman"
CREW_SQUAD = CREW_FOLDER + "/Squad_Ger_RecoveryCrew"
CREW_SIZE = 3
EFFECT_FOLDER = "/Game/RTS_Survival/Blueprints/TechTree/GerTechs/FieldKits"
EFFECT_NAME = "TEBP_Ger_FieldKitRecoveryCrews"
MATERIAL_FOLDER = "/Game/RTS_Survival/Materials/RadiusMaterials"
MATERIAL_NAME = "M_RecoveryCrewYardRadius"
BUTTONS = "/Game/RTS_Survival/Blueprints/GameUI/ActionUI/Data/Buttons_DataTableb"
# Placeholder until the owner picks one: the old repair upgrade tech's icon.
ICON = "/Game/RTS_Survival/Textures/GameUI/TechTree/GerTech/T_TechIcon_RepairUpgrade"
RESEARCH_TITLE = "<Text_Title>Field Kit: Recovery Crews</>"
RESEARCH_TEXT = ("Three Scavenger repairmen stand outside every Light Steel Forge and Medium Tank Factory and repair "
                 "damaged vehicles nearby. They cannot be hurt and leave only when the factory packs up or is "
                 "destroyed. Select a factory to see its repair range. \\n<Text_sExp>Field kit:</> for factories "
                 "already deployed and every new one, for this mission only")
RACK = ("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/MedFactory/SchuerzenRack/"
        "Ger_Bxp_MedFactorySchuerzenRack")
RESEARCH_COMPONENT = "RecoveryCrewsKitResearch"
# The slot the other kits use first on their expansion, so kits sit in the same place on every expansion.
RESEARCH_INDEX = 10
# Proposal: the other kits' price, until the owner sets this kit's.
RESEARCH_COSTS = {"Resource_Radixite": 900, "Resource_VehicleParts": 250}
GERMAN_FACTIONS = ("GER_BREAKTHROUGH_DOCTRINE", "GER_STRIKE_DIVISION")
CONTROLLER = "/Game/RTS_Survival/Blueprints/Player/RTS_BP_PlayerController"

FAILURES = []


def log(message):
    unreal.log("FIELDKIT_SETUP " + message)


def fail(message):
    FAILURES.append(message)
    unreal.log_error("FIELDKIT_SETUP_FAIL " + message)


def enum_value(enum_class, cpp_name):
    wanted = cpp_name.replace("_", "").lower()
    for attribute in dir(enum_class):
        if attribute.isupper() and attribute.replace("_", "").lower() == wanted:
            return getattr(enum_class, attribute)
    raise RuntimeError(f"{enum_class.__name__} has no {cpp_name}; is this editor running the new C++?")


def save(path, label):
    if not unreal.EditorAssetLibrary.save_asset(path.split(".")[0], only_if_is_dirty=False):
        fail(f"save {label} ({path}) - another editor probably has it loaded")
        return False
    log(f"saved {label}")
    return True


def gather(blueprint):
    """(variable name, editable template, inherited) of every component; inherited ones as this Blueprint's
    override, so an edit stays on the child instead of changing the parent's template."""
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    library = unreal.SubobjectDataBlueprintFunctionLibrary
    result = []
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
        data = library.get_data(handle)
        template = library.get_object_for_blueprint(data, blueprint)
        if template is not None:
            result.append((str(library.get_variable_name(data)), template, bool(library.is_inherited_component(data))))
    return result


def component_of_class(blueprint, class_name):
    """The Blueprint's own override of its first component of this C++ class (subclasses count)."""
    found = [template for _, template, _ in gather(blueprint) if isinstance(template, getattr(unreal, class_name))]
    if not found:
        raise RuntimeError(f"no {class_name} on {blueprint.get_name()}")
    return found[0]


def child_blueprint(parent_path, target_path):
    if unreal.EditorAssetLibrary.does_asset_exist(target_path):
        return unreal.load_asset(target_path)
    parent = unreal.load_asset(parent_path)
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", unreal.BlueprintEditorLibrary.generated_class(parent))
    folder, name = target_path.rsplit("/", 1)
    blueprint = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.Blueprint, factory)
    if blueprint is None:
        raise RuntimeError(f"could not create {target_path}")
    log(f"created {name} (child of {parent_path.rsplit('/', 1)[1]})")
    return blueprint


def add_component(blueprint, component_class, name):
    for variable_name, template, inherited in gather(blueprint):
        if not inherited and (variable_name == name or template.get_name().startswith(name)):
            return template
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    root = subsystem.k2_gather_subobject_data_for_blueprint(blueprint)[0]
    params = unreal.AddNewSubobjectParams()
    params.set_editor_property("parent_handle", root)
    params.set_editor_property("new_class", component_class)
    params.set_editor_property("blueprint_context", blueprint)
    handle, reason = subsystem.add_new_subobject(params)
    if not unreal.SubobjectDataBlueprintFunctionLibrary.is_handle_valid(handle):
        fail(f"add {name} to {blueprint.get_name()}: {reason}")
        return None
    subsystem.rename_subobject(handle, unreal.Text(name))
    return unreal.SubobjectDataBlueprintFunctionLibrary.get_object(
        unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle))


# ------------------------------------------------------------------------------------------------------------------
# crew
# ------------------------------------------------------------------------------------------------------------------

def set_crewman_flags(blueprint):
    rts = component_of_class(blueprint, "RTSComponent")
    rts.set_editor_property("bAddToGameState", False)
    health = component_of_class(blueprint, "HealthComponent")
    health.set_editor_property("bIsInvulnerable", True)
    selection = component_of_class(blueprint, "SelectionComponent")
    selection.set_editor_property("bNeverSelectable", True)


def check_crewman_flags(blueprint):
    rts = component_of_class(blueprint, "RTSComponent")
    health = component_of_class(blueprint, "HealthComponent")
    selection = component_of_class(blueprint, "SelectionComponent")
    values = (rts.get_editor_property("bAddToGameState"), health.get_editor_property("bIsInvulnerable"),
              selection.get_editor_property("bNeverSelectable"))
    log(f"crewman flags add_to_game_state={values[0]} invulnerable={values[1]} never_selectable={values[2]}")
    if values != (False, True, True):
        fail(f"crewman flags did not stick: {values}")


def step_crew():
    crewman = child_blueprint(SCAVENGERS + "/Ger_Inf_Scavenger", CREWMAN)
    crewman.modify()
    set_crewman_flags(crewman)
    unreal.BlueprintEditorLibrary.compile_blueprint(crewman)
    # A compile can rebuild the override templates; set again after it, then check what will be saved.
    set_crewman_flags(crewman)
    check_crewman_flags(crewman)
    save(CREWMAN, "Ger_Inf_RecoveryCrewman")

    squad = child_blueprint(SCAVENGERS + "/Squad_Ger_Scavengers", CREW_SQUAD)
    squad.modify()
    crewman_class = unreal.BlueprintEditorLibrary.generated_class(crewman)

    def set_squad():
        cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(squad))
        cdo.set_editor_property("SquadUnitClasses", [crewman_class] * CREW_SIZE)
        component_of_class(squad, "RTSComponent").set_editor_property("bSkipTechnologyUpgrades", True)

    set_squad()
    unreal.BlueprintEditorLibrary.compile_blueprint(squad)
    set_squad()
    cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(squad))
    units = [str(unit) for unit in cdo.get_editor_property("SquadUnitClasses")]
    skip = component_of_class(squad, "RTSComponent").get_editor_property("bSkipTechnologyUpgrades")
    log(f"crew squad units={units} skip_technologies={skip}")
    if len(units) != CREW_SIZE or not all("Ger_Inf_RecoveryCrewman" in unit for unit in units) or not skip:
        fail("crew squad setup did not stick")
    save(CREW_SQUAD, "Squad_Ger_RecoveryCrew")


# ------------------------------------------------------------------------------------------------------------------
# effect
# ------------------------------------------------------------------------------------------------------------------

def step_effect():
    path = f"{EFFECT_FOLDER}/{EFFECT_NAME}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        blueprint = unreal.load_asset(path)
    else:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", unreal.TE_RecoveryCrewKit)
        blueprint = unreal.AssetToolsHelpers.get_asset_tools().create_asset(EFFECT_NAME, EFFECT_FOLDER, unreal.Blueprint,
                                                                            factory)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    save(path, EFFECT_NAME)
    cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
    if cdo.get_editor_property("Technology") != enum_value(unreal.Technology, KIT_TECH):
        fail(f"{EFFECT_NAME} technology is {cdo.get_editor_property('Technology')}")
    if not unreal.EditorAssetLibrary.does_asset_exist(CREW_SQUAD):
        fail("the effect's default crew squad does not exist yet; run the crew step")


# ------------------------------------------------------------------------------------------------------------------
# material
# ------------------------------------------------------------------------------------------------------------------

# Same conventions as Source/Tools/AuraRadii/build_aura_radius_materials.py: p is the pixel in cm from the disc's
# centre, the factory covers the middle, so every motif sits towards the ring.
YARD_CODE = """
struct FYard
{
    float Stroke(float Distance, float HalfWidth, float Softness) { return 1.0 - smoothstep(HalfWidth - Softness, HalfWidth + Softness, abs(Distance)); }
    float Inside(float Distance, float Softness) { return 1.0 - smoothstep(-Softness, Softness, Distance); }
    float4 Over(float4 Below, float3 Color, float Alpha) { return float4(Below.rgb * (1.0 - Alpha) + Color * Alpha, Below.a + Alpha * (1.0 - Below.a)); }
    float Box(float2 Position, float2 HalfSize) { float2 Offset = abs(Position) - HalfSize; return length(max(Offset, 0.0)) + min(max(Offset.x, Offset.y), 0.0); }
    float2 Rotate(float2 Position, float Angle) { float c = cos(Angle); float s = sin(Angle); return float2(c * Position.x + s * Position.y, -s * Position.x + c * Position.y); }
    // Open-end wrench along +x, Size is its full length.
    float Wrench(float2 Position, float Size)
    {
        float Handle = Box(Position, float2(Size * 0.36, Size * 0.055)) - Size * 0.015;
        float2 HeadCentre = Position - float2(Size * 0.38, 0.0);
        float Head = length(HeadCentre) - Size * 0.14;
        float Jaw = Box(HeadCentre - float2(Size * 0.1, 0.0), float2(Size * 0.11, Size * 0.055));
        float2 TailCentre = Position + float2(Size * 0.38, 0.0);
        float Tail = length(TailCentre) - Size * 0.1;
        float TailHole = length(TailCentre) - Size * 0.045;
        return max(max(min(min(Handle, Head), Tail), -Jaw), -TailHole);
    }
    // Hammer along +x, head at +x.
    float Hammer(float2 Position, float Size)
    {
        float Handle = Box(Position + float2(Size * 0.05, 0.0), float2(Size * 0.38, Size * 0.045)) - Size * 0.01;
        float Head = Box(Position - float2(Size * 0.36, 0.0), float2(Size * 0.08, Size * 0.2)) - Size * 0.015;
        return min(Handle, Head);
    }
};
FYard Yard;
float Radius = max(RadiusCm, 100.0);
float2 p = (UV - 0.5) * 2.0 * Radius;
float Radial = length(p);
float Angle = atan2(p.y, p.x);
float Edge = Radial - Radius;
float Pixel = max(fwidth(Radial), 1.0);
float4 Result = float4(0.0, 0.0, 0.0, 0.0);

float3 Amber = float3(0.62, 0.34, 0.035);
float3 Olive = float3(0.16, 0.2, 0.08);
float3 Steel = float3(0.15, 0.16, 0.17);
float3 Light = float3(0.27, 0.29, 0.3);
float3 Dark = float3(0.012, 0.012, 0.01);
float3 Cream = float3(0.6, 0.55, 0.42);
float Motif = clamp(Radius * 0.045, 55.0, 120.0);
float Covered = Yard.Inside(Edge, Pixel);

// The yard: an olive wash, stronger towards the edge.
Result = Yard.Over(Result, Olive, Covered * (0.1 + 0.12 * smoothstep(Radius * 0.4, Radius, Radial)));

// Border: a workshop-floor hazard band, yellow and black stripes creeping round the ring like a slow conveyor.
float BandHalf = Motif * 0.42;
float BandCentre = Radius - BandHalf - 4.0;
float Band = abs(Radial - BandCentre) - BandHalf;
// A whole number of stripes round the ring, so the pattern has no seam where the angle wraps.
float StripeCount = max(12.0, floor(6.2831853 * BandCentre / (Motif * 1.3)));
float StripePeriod = 6.2831853 * BandCentre / StripeCount;
float Stripe = frac(Angle / 6.2831853 * StripeCount + (Radial - BandCentre) / StripePeriod - Time * 0.25);
float StripeMask = smoothstep(0.46, 0.5, Stripe) * (1.0 - smoothstep(0.96, 1.0, Stripe));
Result = Yard.Over(Result, Dark, Yard.Inside(Band - 6.0, 6.0) * 0.55);
Result = Yard.Over(Result, lerp(Amber, Dark, StripeMask), Yard.Inside(Band, Pixel) * 0.95);
Result = Yard.Over(Result, Dark, Yard.Stroke(Band, 2.5, Pixel));

// Inside the band: a ring of track links, the kind of spare a recovery crew carries.
float LinkRadius = BandCentre - BandHalf - Motif * 0.75;
float LinkPitch = Motif * 0.95;
float LinkCount = max(24.0, floor(6.2831853 * LinkRadius / LinkPitch));
float LinkCell = (frac(Angle / 6.2831853 * LinkCount) - 0.5) * 6.2831853 * LinkRadius / LinkCount;
float2 LinkPosition = float2(LinkCell, Radial - LinkRadius);
float Link = Yard.Box(LinkPosition, float2(LinkPitch * 0.36, Motif * 0.36)) - 6.0;
float Horn = Yard.Box(LinkPosition, float2(LinkPitch * 0.07, Motif * 0.16));
Result = Yard.Over(Result, Dark, Yard.Inside(Link - 5.0, 5.0) * 0.45);
Result = Yard.Over(Result, lerp(Steel, Light, saturate(0.5 - LinkPosition.y / Motif)), Yard.Inside(Link, Pixel) * 0.8);
Result = Yard.Over(Result, Dark, Yard.Inside(Horn, Pixel) * 0.7);

// The three crews: badges with a crossed wrench and hammer, walking slowly round the yard, each with a work pulse.
float BadgeOrbit = LinkRadius - Motif * 2.5;
float BadgeRadius = Motif * 1.35;
for (int Crew = 0; Crew < 3; ++Crew)
{
    float CrewAngle = Time * 0.12 + Crew * 2.0943951;
    float2 Centre = BadgeOrbit * float2(cos(CrewAngle), sin(CrewAngle));
    float2 q = p - Centre;
    float Badge = length(q) - BadgeRadius;
    float PulsePhase = frac(Time * 0.7 + Crew / 3.0);
    float Pulse = length(q) - BadgeRadius * (1.0 + PulsePhase * 0.9);
    Result = Yard.Over(Result, Amber, Yard.Stroke(Pulse, 4.0, Pixel) * (1.0 - PulsePhase) * 0.7);
    Result = Yard.Over(Result, Dark, Yard.Inside(Badge - 8.0, 8.0) * 0.6);
    Result = Yard.Over(Result, Olive * 0.6, Yard.Inside(Badge, Pixel) * 0.95);
    Result = Yard.Over(Result, Amber, Yard.Stroke(Badge, 4.0, Pixel));
    float ToolSize = BadgeRadius * 1.45;
    float Tools = min(Yard.Wrench(Yard.Rotate(q, 0.7853982), ToolSize), Yard.Hammer(Yard.Rotate(q, -0.7853982 + 3.1415927), ToolSize));
    Result = Yard.Over(Result, Cream, Yard.Inside(Tools, Pixel));
}

// Outer line.
Result = Yard.Over(Result, Amber, Yard.Stroke(Edge, 5.0, Pixel));
return Result;
"""


def find_custom(material):
    for index in range(8):
        found = unreal.find_object(None, material.get_path_name() + ":MaterialExpressionCustom_" + str(index))
        if found:
            return found
    return None


def build_new_material():
    library = unreal.MaterialEditingLibrary
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    material = tools.create_asset(MATERIAL_NAME, MATERIAL_FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_SURFACE)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ALPHA_COMPOSITE)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    material.set_editor_property("translucency_pass", unreal.MaterialTranslucencyPass.MTP_AFTER_DOF)
    custom = library.create_material_expression(material, unreal.MaterialExpressionCustom, -300, 0)
    custom.set_editor_property("code", YARD_CODE)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    custom.set_editor_property("description", "RecoveryCrewYard")
    inputs = []
    for input_name in ["UV", "Time", "RadiusCm"]:
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", input_name)
        inputs.append(entry)
    custom.set_editor_property("inputs", inputs)
    uv = library.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate, -700, -200)
    library.connect_material_expressions(uv, "", custom, "UV")
    time = library.create_material_expression(material, unreal.MaterialExpressionTime, -700, -120)
    library.connect_material_expressions(time, "", custom, "Time")
    radius = library.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -700, -40)
    radius.set_editor_property("parameter_name", "RadiusCm")
    radius.set_editor_property("default_value", 2800.0)
    library.connect_material_expressions(radius, "", custom, "RadiusCm")
    colour = library.create_material_expression(material, unreal.MaterialExpressionComponentMask, -80, -100)
    for channel, keep in zip("rgba", (True, True, True, False)):
        colour.set_editor_property(channel, keep)
    library.connect_material_expressions(custom, "", colour, "")
    opacity = library.create_material_expression(material, unreal.MaterialExpressionComponentMask, -80, 100)
    for channel, keep in zip("rgba", (False, False, False, True)):
        opacity.set_editor_property(channel, keep)
    library.connect_material_expressions(custom, "", opacity, "")
    brightness = library.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -80, -220)
    brightness.set_editor_property("parameter_name", "Brightness")
    brightness.set_editor_property("default_value", 1.6)
    emissive = library.create_material_expression(material, unreal.MaterialExpressionMultiply, 120, -100)
    library.connect_material_expressions(colour, "", emissive, "A")
    library.connect_material_expressions(brightness, "", emissive, "B")
    library.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    library.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    return material


def step_material():
    path = f"{MATERIAL_FOLDER}/{MATERIAL_NAME}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        material = unreal.load_asset(path)
        custom = find_custom(material)
        if custom is None:
            fail(f"no Custom node in {path}")
            return
        # Only the code changes: pooled radius actors may hold the material.
        custom.set_editor_property("code", YARD_CODE)
    else:
        material = build_new_material()
    unreal.MaterialEditingLibrary.recompile_material(material)
    save(path, MATERIAL_NAME)


# ------------------------------------------------------------------------------------------------------------------
# buttons, research, techmap
# ------------------------------------------------------------------------------------------------------------------

def text_value(text):
    return '"' + text.replace('"', "'") + '"'


def step_buttons():
    table = unreal.load_asset(BUTTONS)
    rows = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    research = next(row for row in rows if row["Name"] == "IdResearchTechnology")
    icon_name = ICON.split("/")[-1]
    key = str(int(enum_value(unreal.Technology, KIT_TECH).value))
    research["CustomTypeMapping"][key] = (
        f"(CustomTitle={text_value(RESEARCH_TITLE)},CustomDescription={text_value(RESEARCH_TEXT)},"
        f"CustomIcon=\"/Script/Engine.Texture2D'{ICON}.{icon_name}'\")")
    if not unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(table, json.dumps(rows)):
        fail("Buttons_DataTableb import")
        return
    check = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))
    if len(check) != len(rows) or key not in next(r for r in check if r["Name"] == "IdResearchTechnology")[
            "CustomTypeMapping"]:
        fail("Buttons_DataTableb readback")
        return
    log(f"research row key {key}")
    save(BUTTONS, "Buttons_DataTableb")


def step_research():
    blueprint = unreal.load_asset(RACK)
    existing = [(name, template) for name, template, _ in gather(blueprint)
                if template.get_class().get_name() == "ResearchTechnologyAbilityComp"]
    for name, template in existing:
        if name.startswith(RESEARCH_COMPONENT):
            continue
        # Another kit on the rack must not sit in this kit's slot.
        for faction, settings in template.get_editor_property("TechAbilitySettingsPerFaction").items():
            if settings.get_editor_property("PreferredAbilityIndex") == RESEARCH_INDEX:
                fail(f"Schuerzen Rack component {name} already uses slot {RESEARCH_INDEX} for {faction}")
    template = add_component(blueprint, unreal.ResearchTechnologyAbilityComp, RESEARCH_COMPONENT)
    if template is None:
        return
    unit_cost = unreal.UnitCost()
    unit_cost.import_text("(ResourceCosts=(" + ",".join(f"({name}, {amount})" for name, amount in
                                                         RESEARCH_COSTS.items()) + "))")
    settings_map = template.get_editor_property("TechAbilitySettingsPerFaction")
    for faction in GERMAN_FACTIONS:
        data = unreal.new_object(unreal.ResearchTechnologyAbilityTechnologyData, outer=template)
        data.set_editor_property("technology", enum_value(unreal.Technology, KIT_TECH))
        data.set_editor_property("costs", unit_cost)
        settings = unreal.ResearchTechnologyAbilitySettings()
        settings.set_editor_property("PreferredAbilityIndex", RESEARCH_INDEX)
        settings.set_editor_property("TechnologyData", data)
        settings_map[getattr(unreal.RTSFaction, faction)] = settings
    template.set_editor_property("TechAbilitySettingsPerFaction", settings_map)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    research = [name for name, template_, _ in gather(blueprint)
                if template_.get_class().get_name() == "ResearchTechnologyAbilityComp"]
    log(f"schuerzen rack research components {research}")
    save(RACK, "Ger_Bxp_MedFactorySchuerzenRack")


def step_techmap():
    effect = f"{EFFECT_FOLDER}/{EFFECT_NAME}.{EFFECT_NAME}_C"
    command = f"RTS.TechSetup.AddMakeMapEntries {CONTROLLER} GetPlayerTechs {KIT_TECH}={effect}"
    unreal.SystemLibrary.execute_console_command(None, command)
    log("techmap command sent; see RTS_TECH_SETUP RESULT and map_returned=1 in the log")


STEPS = {"crew": step_crew, "effect": step_effect, "material": step_material, "buttons": step_buttons,
         "research": step_research, "techmap": step_techmap}
ORDER = ["crew", "effect", "material", "buttons", "research", "techmap"]


def main(arguments):
    selected = [argument for argument in arguments if argument in STEPS] or ORDER
    for step in selected:
        log(f"step {step}")
        try:
            STEPS[step]()
        except Exception:  # noqa: BLE001 - one failing step must not hide the others
            fail(f"step {step} raised {traceback.format_exc()}")
    log("RESULT " + ("PASS" if not FAILURES else "FAIL " + " | ".join(f[:300] for f in FAILURES)))


try:
    main(sys.argv[1:])
finally:
    if "--keep-open" not in sys.argv:
        unreal.SystemLibrary.quit_editor()
