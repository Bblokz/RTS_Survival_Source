"""Assigns per-gun crew montages to AnimBp_SquadUnit class defaults from a json plan.

Commandlet (DebugGame, so every crew montage field exists):
  UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script=<this file> -unattended -nullrhi
Input: the plan named by the environment variable TWCREW_ASSIGN (json):
  {"overrides": [{"role": "loader",                        gunner | loader | spotter | additional_loader
                  "subtypes": ["Squad_Ger_LefH18"],
                  "montage": "Crew/LefH18/Montage_TW_LefH18_Loader",      under TeamWeaponAnims
                  "left": "...", "idle": "...",                           optional
                  "react": true}]}
Each item becomes a new override inserted first for its role; its subtypes are taken out of every other override of
that role so each subtype keeps exactly one match. The commander role is only written when the plan says
"allow_commander": true; without it its export text is compared before and after and nothing is saved when it differs.
Optional "base": {"commander": "Commander/Montage_..."} replaces the montage a role plays without an override.
Output: Saved/TWCrewAnims/assign_<plan name>.json with the role texts before and after.
"""
import json
import os
import unreal

ANIM_BP = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/AnimBp_SquadUnit'
ANIMS = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/TeamWeaponAnims/'
ROLES = ('gunner', 'loader', 'spotter', 'additional_loader')
ALL_ROLES = ROLES + ('commander',)


def log(text):
    unreal.log_warning('TWCREW_ASSIGN ' + text)


def montage_ref(relative_path):
    name = relative_path.split('/')[-1]
    if unreal.load_asset(ANIMS + relative_path) is None:
        raise RuntimeError('missing montage ' + relative_path)
    return "\"/Script/Engine.AnimMontage'%s%s.%s'\"" % (ANIMS, relative_path, name)


def entry_text(item):
    parts = ['Montage=' + montage_ref(item['montage'])]
    if item.get('left'):
        parts.append('LeftSideMontage=' + montage_ref(item['left']))
    parts.append('bReactToWeaponFire=' + ('True' if item.get('react', False) else 'False'))
    if item.get('idle'):
        parts.append('IdleLoopMontage=' + montage_ref(item['idle']))
    if item.get('left_idle'):
        parts.append('LeftSideIdleLoopMontage=' + montage_ref(item['left_idle']))
    return '(' + ','.join(parts) + ')'


def strip_subtypes(override_text, subtypes):
    """Removes whole subtype names only: Squad_Rus_80mm_Mortar must not eat part of a longer name."""
    start = override_text.find('SquadSubtypes=(')
    if start < 0:
        return override_text
    start += len('SquadSubtypes=(')
    end = override_text.find(')', start)
    kept = [name for name in override_text[start:end].split(',') if name and name not in subtypes]
    return override_text[:start] + ','.join(kept) + override_text[end:]


def role_texts(montages):
    return {role: montages.get_editor_property(role).export_text() for role in ALL_ROLES}


def main():
    plan_path = os.environ['TWCREW_ASSIGN']
    with open(plan_path) as handle:
        plan = json.load(handle)
    blueprint = unreal.load_asset(ANIM_BP)
    cdo = unreal.get_default_object(blueprint.generated_class())
    montages = cdo.get_editor_property('team_weapon_crew_montages')
    before = role_texts(montages)

    for item in plan['overrides']:
        role_name = item['role']
        if role_name not in ROLES and not (role_name == 'commander' and plan.get('allow_commander')):
            raise RuntimeError('role not allowed: ' + role_name)
        role = montages.get_editor_property(role_name)
        added = unreal.TeamWeaponCrewMontageOverride()
        added.import_text('(SquadSubtypes=(%s),Entry=%s)' % (','.join(item['subtypes']), entry_text(item)))
        new_overrides = [added]
        for existing in role.get_editor_property('overrides'):
            text = strip_subtypes(existing.export_text(), item['subtypes'])
            if 'SquadSubtypes=()' in text:
                continue
            copy = unreal.TeamWeaponCrewMontageOverride()
            copy.import_text(text)
            new_overrides.append(copy)
        role.set_editor_property('overrides', new_overrides)
        montages.set_editor_property(role_name, role)

    for role_name, montage in plan.get('base', {}).items():
        if role_name == 'commander' and not plan.get('allow_commander'):
            raise RuntimeError('role not allowed: ' + role_name)
        loaded = unreal.load_asset(ANIMS + montage)
        if loaded is None:
            raise RuntimeError('missing montage ' + montage)
        role = montages.get_editor_property(role_name)
        base = role.get_editor_property('base')
        base.set_editor_property('montage', loaded)
        role.set_editor_property('base', base)
        montages.set_editor_property(role_name, role)

    cdo.set_editor_property('team_weapon_crew_montages', montages)
    after = role_texts(cdo.get_editor_property('team_weapon_crew_montages'))
    commander_same = before['commander'] == after['commander']
    log('commander unchanged=%s' % commander_same)
    saved = False
    if commander_same or plan.get('allow_commander'):
        saved = bool(unreal.EditorAssetLibrary.save_loaded_asset(blueprint, False))
    out_name = 'assign_' + os.path.splitext(os.path.basename(plan_path))[0] + '.json'
    with open(unreal.Paths.project_saved_dir() + 'TWCrewAnims/' + out_name, 'w') as handle:
        json.dump({'saved': saved, 'commander_unchanged': commander_same, 'before': before, 'after': after},
                  handle, indent=1)
    if not saved:
        raise RuntimeError('Crew montage assignment was not saved: ' + out_name)
    log('DONE overrides=%d saved=%s' % (len(plan['overrides']), saved))


main()
