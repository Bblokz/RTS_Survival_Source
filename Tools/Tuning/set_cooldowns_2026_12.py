"""Longer global ability cooldowns (user decision 2026-12-02, after the building price rise of b9be4066).

Mapping the user gave: 60 -> 120, 90 -> 150, 150 -> 250, 180 -> 280, 210 -> 300, 240 -> 300; 360 and 420 stay.
Applied to the player (German) templates only; Soviet and test templates keep theirs.

Every template has an explicit (old, new) pair below, so a re-run is safe: a template already at its new value is
skipped, one at neither value is reported and left alone (an authoring script changed it since). The authoring
scripts (Tools/Commanders, CompositeDrop, FireStrikes, IronStorm, ...) still write the old cooldowns: re-run this
script after any of them.

The data asset holds templates of classes the Development DLL lacks, so run it headless on the DebugGame build under
Saved/AgentLocks/da_globalabilities.lockdir (and debuggame_build.lockdir):
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file>
Set READ_ONLY = True to only list what would change. Report: Saved/CooldownTuning/cooldowns_<time>.txt, also logged
with the [CooldownTuning] prefix.

Struct values are copied through export_text/import_text into a fresh struct: a struct read from get_editor_property
can alias the memory of the template it came from.
"""
import os
import time

import unreal

READ_ONLY = False
DA_PATH = "/Game/RTS_Survival/Blueprints/GlobalAbilitySystem/DA_GlobalAbilitySystem"
LOG_PREFIX = "[CooldownTuning] "
SAVE_RETRIES = 12
SAVE_RETRY_SECONDS = 10.0

# Template key (Python enum name) -> (old cooldown, new cooldown) in seconds.
COOLDOWNS = {
    # Tier I
    "GA_GER_RECON_FLIGHT": (60, 120),
    "GA_GER_PZ_I_HARVESTER_DROP": (60, 120),
    "GA_GER_FLARE_CURTAIN": (90, 150),
    "GA_GER_MASSIVE_FLARE": (90, 150),
    "GA_HARVESTER_DROP": (90, 150),
    "GA_GER_MARDER_SCAVENGER_DROP": (90, 150),
    "GA_GER_RADIXITE_METAL_SUPPLY_DROP": (90, 150),
    "GA_GER_CONSTRUCTION_SUPPLY_DROP": (90, 150),
    "GA_GER_RADIXITE_CACHE_DROP": (90, 150),
    "GA_GER_VEHICLE_PARTS_SUPPLY_DROP": (90, 150),
    "GA_GER_ELITE_SCAVENGERS_PARADROP": (90, 150),
    "GA_GER_FLAK88_DROP": (90, 150),
    "GA_GER_RADIXITE_PZ_II_DROP": (90, 150),
    "GA_GER_RED_SPINE_DROP": (90, 150),
    "GA_GER_RAIL_TROOPERS_PARADROP": (90, 150),
    "GA_GER_LIGHT_BRINGERS_PARADROP": (90, 150),
    "GA_GER_FEUER_STURM_PARADROP": (90, 150),
    "GA_BF109_STRAFING": (90, 150),
    "GA_GER_PUMA_DROP": (90, 150),
    "GA_GER_IRON_STORM_PARADROP": (90, 150),
    "GA_GER_SPIES_INFILTRATION": (180, 280),
    # Tier II
    "GA_GER_RADIXITE_PZ_II_MARDER_DROP": (150, 250),
    "GA_GER_FLAK_LUCHS_STUG_DROP": (150, 250),
    "GA_GER_SPOTTER_PZ_III_DROP": (150, 250),
    "GA_GER_PZ38T_RAILGUN_DROP": (150, 250),
    "GA_GER_RAIL_TROOPERS_DROP": (150, 250),
    "GA_GER_PAK_PIT_DROP": (150, 250),
    "GA_GER_RADIXITE_PZ_III_WESPE_DROP": (150, 250),
    "GA_GER_PZ_JAGER_LASER_DROP": (150, 250),
    "GA_GER_RED_SPINE_PAIR_DROP": (150, 250),
    "GA_GER_PARATROOPERS": (180, 280),
    "GA_GER_SFH18_DROP": (180, 280),
    "GA_GER_ELITE_SCAVENGERS_PAK_DROP": (180, 280),
    "GA_GER_STURM_PIONIEREN_PAK_PIT_DROP": (180, 280),
    "GA_GER_PZ_III_FLAMM_DROP": (180, 280),
    "GA_GER_PZ_GREN_IRON_STORM_PARADROP": (180, 280),
    # Tier III
    "GA_BARRAGE": (180, 280),
    "GA_GER_AIR_MINEFIELD": (180, 280),
    "GA_JU87_STRAFING": (180, 280),
    "GA_ME410_AIRSTRIKE": (180, 280),
    "GA_2X_BF110_STRAFING": (210, 300),
    "GA_GER_INCENDIARY_JU87": (210, 300),
    "GA_HEAVY_CARPET_JU390B_250_GR": (240, 300),
    "GA_3X_JU87_STRAFING": (240, 300),
    "GA_2X_HORTENTRAFING": (240, 300),
    "GA_LARGE_BARRAGE": (240, 300),
    "GA_GER_RAIL_BOMBARDMENT": (240, 300),
    "GA_GER_LUFTLANDE_STURM": (240, 300),
    "GA_GER_FIELD_BUNKER_DROP": (240, 300),
    "GA_GER_FIRE_BARRAGE": (240, 300),
    "GA_GER_SONNENGEWEHR": (240, 300),
    "GA_GER_FIELD_WORKSHOP_DROP": (240, 300),
    "GA_GER_JU87G_TANK_BUSTERS": (240, 300),
    "GA_GER_FELS_KRIEGER_DROP": (240, 300),
}


def enum_name(value):
    return getattr(value, "name", None) or str(value).split(".")[-1]


def cooldown_of(obj):
    return int(obj.get_editor_property("m_ability_costs").get_editor_property("cool_down_time"))


def fingerprint(obj):
    """Everything in the cost state, the tier and the title: proves a write touched only the cooldown."""
    return "%s|%s|%s" % (obj.get_editor_property("m_ability_costs").export_text(),
                         enum_name(obj.get_editor_property("m_ability_tier")),
                         obj.get_editor_property("m_ui_settings").get_editor_property("title"))


def rebuilt_cost_state(cost_state, cooldown):
    fresh = type(cost_state)()
    fresh.import_text(cost_state.export_text())
    fresh.set_editor_property("cool_down_time", cooldown)
    fresh.set_editor_property("cool_down_remaining", 0)
    before = cost_state.get_editor_property("costs").get_editor_property("resource_costs")
    after = fresh.get_editor_property("costs").get_editor_property("resource_costs")
    if {enum_name(k): int(v) for k, v in before.items()} != {enum_name(k): int(v) for k, v in after.items()}:
        raise RuntimeError("costs changed in the rebuild")
    return fresh


def disk_path(asset_path):
    content = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir())
    return os.path.join(content, asset_path[len("/Game/"):] + ".uasset")


def save_to_disk(asset, lines):
    """Saves and proves the file changed: while another process holds the package the save fails (error 32)."""
    file_path = disk_path(DA_PATH)
    for attempt in range(SAVE_RETRIES):
        before = os.path.getmtime(file_path)
        unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
        if os.path.getmtime(file_path) > before:
            lines.append("SAVED %s" % file_path)
            return True
        lines.append("save did not reach disk (error 32?), retry %d" % attempt)
        time.sleep(SAVE_RETRY_SECONDS)
    lines.append("SAVE FAILED")
    return False


def run():
    lines = []
    asset = unreal.load_asset(DA_PATH)
    if asset is None:
        return ["RESULT FAIL: could not load " + DA_PATH]
    templates = asset.get_editor_property("m_ability_templates_by_type")
    by_name = {enum_name(key): obj for key, obj in templates.items()}
    lines.append("%d templates" % len(templates))

    changes, problems = [], []
    for name, (old, new) in COOLDOWNS.items():
        obj = by_name.get(name)
        if obj is None:
            problems.append("%s: no template" % name)
            continue
        current = cooldown_of(obj)
        if current == new:
            lines.append("  %-40s %4d already" % (name, current))
        elif current == old:
            changes.append((name, obj, current, new))
            lines.append("  %-40s %4d -> %d" % (name, current, new))
        else:
            problems.append("%s: cooldown %d is neither the old %d nor the new %d, left alone" % (
                name, current, old, new))
    lines += ["PROBLEM " + p for p in problems]
    for name, obj in sorted(by_name.items()):
        if name not in COOLDOWNS and obj is not None:
            lines.append("  untouched %-40s %4d" % (name, cooldown_of(obj)))

    if READ_ONLY or not changes:
        return lines + ["RESULT PASS (read-only): %d to change, %d problems" % (len(changes), len(problems))]

    others_before = {name: fingerprint(obj) for name, obj in by_name.items()
                     if obj is not None and name not in dict((c[0], 1) for c in changes)}
    rebuilt = []
    try:
        for name, obj, current, new in changes:
            rebuilt.append((obj, rebuilt_cost_state(obj.get_editor_property("m_ability_costs"), new)))
    except Exception as error:
        return lines + ["ERROR %s" % error, "RESULT FAIL: NOT SAVED"]
    for obj, cost_state in rebuilt:
        obj.set_editor_property("m_ability_costs", cost_state)

    wrong = [name for name, obj, current, new in changes if cooldown_of(obj) != new]
    drift = [name for name, text in others_before.items() if fingerprint(by_name[name]) != text]
    if wrong or drift:
        return lines + ["WRONG %s" % wrong, "DRIFT %s" % drift, "RESULT FAIL: NOT SAVED"]
    if not save_to_disk(asset, lines):
        return lines + ["RESULT FAIL"]
    return lines + ["RESULT PASS: %d cooldowns changed, %d problems" % (len(changes), len(problems))]


def main():
    lines = run()
    report_dir = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()),
                              "CooldownTuning")
    os.makedirs(report_dir, exist_ok=True)
    report = os.path.join(report_dir, "cooldowns_%s.txt" % time.strftime("%Y%m%d_%H%M%S"))
    with open(report, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")
    for line in lines:
        unreal.log(LOG_PREFIX + line)
    unreal.log(LOG_PREFIX + "report " + report)


main()
