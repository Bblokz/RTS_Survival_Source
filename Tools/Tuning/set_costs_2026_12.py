"""Dearer global abilities (user decisions 2026-12-02, after the building price rise of b9be4066):
- supply drops x2 (crate contents and the x1 / Scavenger x3 collection unchanged): a normal squad gets about 0.75x
  the price back, Scavengers about 2.25x;
- light air raids x1.5; super-heavy Mammut glider drops x1.5; special weapons (V2, Radixite V-Weapon,
  Sonnengewehr) x1.5. Rounded to 25 radixite; costs stay radixite only.

Every template has an explicit (old, new) radixite pair, so a re-run is safe: a template already at its new price is
skipped, one at neither price is reported and left alone. The authoring scripts still write the old prices: re-run
this script after any of them (and set_cooldowns_2026_12.py).

Run headless on the DebugGame build under Saved/AgentLocks/da_globalabilities.lockdir (and debuggame_build.lockdir):
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file>
Set READ_ONLY = True to only list what would change. Report: Saved/CostTuning/costs_<time>.txt, also logged with the
[CostTuning] prefix.

FUnitCost::ResourceCosts is EditDefaultsOnly, so the cost struct is rebuilt from its exported text (as
Tools/Commanders/make_costs_radixite_only.py does) into a fresh struct.
"""
import os
import time

import unreal

READ_ONLY = False
DA_PATH = "/Game/RTS_Survival/Blueprints/GlobalAbilitySystem/DA_GlobalAbilitySystem"
LOG_PREFIX = "[CostTuning] "
RADIXITE_IMPORT_NAME = "Resource_Radixite"
SAVE_RETRIES = 12
SAVE_RETRY_SECONDS = 10.0

# Template key (Python enum name) -> (old radixite, new radixite).
COSTS = {
    # Supply drops x2.
    "GA_GER_RADIXITE_METAL_SUPPLY_DROP": (400, 800),
    "GA_GER_CONSTRUCTION_SUPPLY_DROP": (400, 800),
    "GA_GER_VEHICLE_PARTS_SUPPLY_DROP": (400, 800),
    "GA_GER_RADIXITE_CACHE_DROP": (500, 1000),
    # Light air raids x1.5.
    "GA_BF109_STRAFING": (200, 300),
    "GA_JU87_STRAFING": (300, 450),
    "GA_ME410_AIRSTRIKE": (400, 600),
    "GA_GER_INCENDIARY_JU87": (450, 675),
    "GA_2X_BF110_STRAFING": (500, 750),
    # Super-heavy glider drops x1.5.
    "GA_GER_JAGD_PANTHER_FLAMER_DROP": (750, 1125),
    "GA_GER_E50_DROP": (1450, 2175),
    "GA_GER_KING_TIGER105_DROP": (1600, 2400),
    "GA_GER_TIGER_RAIL_DROP": (1650, 2475),
    "GA_GER_JAGD_TIGER_DROP": (1700, 2550),
    "GA_GER_JAGD_TIGER_LASER_DROP": (1700, 2550),
    "GA_GER_STURMTIGER_DROP": (1750, 2625),
    "GA_GER_E75_DROP": (1800, 2700),
    "GA_GER_MAUS_DROP": (1875, 2825),
    "GA_GER_E100_DROP": (1900, 2850),
    # Special weapons x1.5.
    "GA_GER_V2_ROCKET": (1800, 2700),
    "GA_GER_RADIXITE_NUKE": (2000, 3000),
    "GA_GER_SONNENGEWEHR": (675, 1000),
}


def enum_name(value):
    return getattr(value, "name", None) or str(value).split(".")[-1]


def resource_map(cost_state):
    resources = cost_state.get_editor_property("costs").get_editor_property("resource_costs")
    return {enum_name(key): int(amount) for key, amount in resources.items()}


def radixite_of(obj):
    costs = resource_map(obj.get_editor_property("m_ability_costs"))
    if len(costs) != 1:
        return None
    name, amount = next(iter(costs.items()))
    return amount if name.replace("_", "").upper() == "RESOURCERADIXITE" else None


def fingerprint(obj):
    return "%s|%s|%s" % (obj.get_editor_property("m_ability_costs").export_text(),
                         enum_name(obj.get_editor_property("m_ability_tier")),
                         obj.get_editor_property("m_ui_settings").get_editor_property("title"))


def find_group(text, field):
    """(start, end) of 'field=(...)' in an exported struct text, balanced parentheses; None when absent."""
    start = text.find(field + "=")
    if start < 0:
        return None
    index = start + len(field) + 1
    depth = 0
    for end in range(index, len(text)):
        if text[end] == "(":
            depth += 1
        elif text[end] == ")":
            depth -= 1
            if depth == 0:
                return start, end + 1
    raise RuntimeError("unbalanced %s in %s" % (field, text))


def rebuilt_cost_state(cost_state, radixite):
    text = cost_state.export_text()
    group = find_group(text, "ResourceCosts")
    if group is None:
        raise RuntimeError("no ResourceCosts in %s" % text)
    new_text = text[:group[0]] + "ResourceCosts=((%s, %d))" % (RADIXITE_IMPORT_NAME, radixite) + text[group[1]:]
    fresh = type(cost_state)()
    fresh.import_text(new_text)
    got = resource_map(fresh)
    if len(got) != 1 or list(got.values())[0] != radixite:
        raise RuntimeError("import gave %s, wanted %d radixite (text %s)" % (got, radixite, new_text))
    for field in ("cool_down_time", "cool_down_remaining"):
        if fresh.get_editor_property(field) != cost_state.get_editor_property(field):
            raise RuntimeError("%s changed in the rebuild (text %s)" % (field, new_text))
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
    for name, (old, new) in COSTS.items():
        obj = by_name.get(name)
        if obj is None:
            problems.append("%s: no template" % name)
            continue
        current = radixite_of(obj)
        if current == new:
            lines.append("  %-40s %5d R already" % (name, current))
        elif current == old:
            changes.append((name, obj, new))
            lines.append("  %-40s %5d -> %d R" % (name, current, new))
        else:
            problems.append("%s: cost %s is neither the old %d nor the new %d R, left alone" % (
                name, resource_map(obj.get_editor_property("m_ability_costs")), old, new))
    lines += ["PROBLEM " + p for p in problems]

    if READ_ONLY or not changes:
        return lines + ["RESULT PASS (read-only): %d to change, %d problems" % (len(changes), len(problems))]

    changed_names = set(change[0] for change in changes)
    others_before = {name: fingerprint(obj) for name, obj in by_name.items()
                     if obj is not None and name not in changed_names}
    rebuilt = []
    try:
        for name, obj, new in changes:
            rebuilt.append((obj, rebuilt_cost_state(obj.get_editor_property("m_ability_costs"), new)))
    except Exception as error:
        return lines + ["ERROR %s" % error, "RESULT FAIL: NOT SAVED"]
    for obj, cost_state in rebuilt:
        obj.set_editor_property("m_ability_costs", cost_state)

    wrong = [name for name, obj, new in changes if radixite_of(obj) != new]
    drift = [name for name, text in others_before.items() if fingerprint(by_name[name]) != text]
    if wrong or drift:
        return lines + ["WRONG %s" % wrong, "DRIFT %s" % drift, "RESULT FAIL: NOT SAVED"]
    if not save_to_disk(asset, lines):
        return lines + ["RESULT FAIL"]
    return lines + ["RESULT PASS: %d costs changed, %d problems" % (len(changes), len(problems))]


def main():
    lines = run()
    report_dir = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()),
                              "CostTuning")
    os.makedirs(report_dir, exist_ok=True)
    report = os.path.join(report_dir, "costs_%s.txt" % time.strftime("%Y%m%d_%H%M%S"))
    with open(report, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")
    for line in lines:
        unreal.log(LOG_PREFIX + line)
    unreal.log(LOG_PREFIX + "report " + report)


main()
