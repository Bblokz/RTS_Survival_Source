"""Assigns the deploy and pack montages of the gun crews (TeamWeaponCrewTransitionMontages of AnimBp_SquadUnit).

Commandlet (an editor build with FTeamWeaponCrewTransitionMontageSet::RoleMontages):
  UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script=<this file> -unattended -nullrhi
Input: the plan named by the environment variable TWCREW_TRANSITIONS (json), montage paths under TeamWeaponAnims:
  {"sets": [{"subtypes": ["Squad_Rus_M1938_122mm"],
             "deploy": {"R": "Transitions/M1938/Montage_TW_M1938_Deploy_R", "L": null},
             "pack": {"R": "...", "L": null},
             "roles": {"Gunner": {"deploy": "...", "pack": "..."},      own drill of that role
                       "Spotter": {}}}]}                                 that role plays no drill
Each set becomes a new override; its subtypes are taken out of every other override. All other overrides stay.
Output: Saved/TWCrewAnims/transitions_<plan name>.json with the text before and after.
"""
import json
import os
import unreal

ANIM_BP = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/AnimBp_SquadUnit'
ANIMS = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/TeamWeaponAnims/'
PROPERTY = 'team_weapon_crew_transition_montages'


def montage_ref(relative_path):
    if not relative_path:
        return 'None'
    if unreal.load_asset(ANIMS + relative_path) is None:
        raise RuntimeError('missing montage ' + relative_path)
    return "\"/Script/Engine.AnimMontage'%s%s.%s'\"" % (ANIMS, relative_path, relative_path.split('/')[-1])


def sides(item):
    return '(RightSideMontage=%s,LeftSideMontage=%s)' % (montage_ref(item.get('R')), montage_ref(item.get('L')))


def set_text(item):
    roles = ','.join('(%s, (Deploy=%s,Pack=%s))' % (role, montage_ref(entry.get('deploy')), montage_ref(entry.get('pack')))
                     for role, entry in sorted(item.get('roles', {}).items()))
    role_part = ',RoleMontages=(%s)' % roles if roles else ''
    return '(Deploy=%s,Pack=%s%s,PlayRate=1.000000)' % (sides(item['deploy']), sides(item['pack']), role_part)


def strip_subtypes(override_text, subtypes):
    start = override_text.index('SquadSubtypes=(') + len('SquadSubtypes=(')
    end = override_text.index(')', start)
    kept = [name for name in override_text[start:end].split(',') if name and name not in subtypes]
    return override_text[:start] + ','.join(kept) + override_text[end:], bool(kept)


def main():
    plan_path = os.environ['TWCREW_TRANSITIONS']
    with open(plan_path) as handle:
        plan = json.load(handle)
    blueprint = unreal.load_asset(ANIM_BP)
    cdo = unreal.get_default_object(blueprint.generated_class())
    montages = cdo.get_editor_property(PROPERTY)
    before = montages.export_text()
    moved = {name for item in plan['sets'] for name in item['subtypes']}
    overrides = []
    for item in plan['sets']:
        added = unreal.TeamWeaponCrewTransitionMontageOverride()
        added.import_text('(SquadSubtypes=(%s),MontageSet=%s)' % (','.join(item['subtypes']), set_text(item)))
        text = added.export_text()
        missing = [role for role in item.get('roles', {}) if '(' + role not in text]
        if missing or any(name not in text for name in item['subtypes']):
            raise RuntimeError('Not accepted by this build: %s %s\n%s' % (item['subtypes'], missing, text))
        overrides.append(added)
    for existing in montages.get_editor_property('overrides'):
        text, is_used = strip_subtypes(existing.export_text(), moved)
        if is_used:
            copy = unreal.TeamWeaponCrewTransitionMontageOverride()
            copy.import_text(text)
            overrides.append(copy)
    montages.set_editor_property('overrides', overrides)
    cdo.set_editor_property(PROPERTY, montages)
    after = cdo.get_editor_property(PROPERTY).export_text()
    saved = bool(unreal.EditorAssetLibrary.save_loaded_asset(blueprint, False))
    out_name = 'transitions_' + os.path.splitext(os.path.basename(plan_path))[0] + '.json'
    with open(unreal.Paths.project_saved_dir() + 'TWCrewAnims/' + out_name, 'w') as handle:
        json.dump({'saved': saved, 'before': before, 'after': after}, handle, indent=1)
    if not saved:
        raise RuntimeError('Crew transition assignment was not saved')
    unreal.log_warning('TWCREW_TRANSITIONS DONE sets=%d overrides=%d' % (len(plan['sets']), len(overrides)))


main()
