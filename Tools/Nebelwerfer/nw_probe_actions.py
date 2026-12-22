"""Read-only: docs of the UECP actions the Nebelwerfer build uses, node handles, and the crew anim Blueprint's data."""
import json
import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/Nebelwerfer/dump/'
B = unreal.UECPScriptBridge
out = {}
for cat, act in (('blueprint', 'place_node'), ('blueprint', 'connect_pins'), ('blueprint', 'disconnect_pins'), ('blueprint', 'add_variable'),
                 ('blueprint', 'set_pin_default'), ('blueprint', 'discover_nodes'), ('blueprint', 'break_pin_links')):
    out['docs ' + act] = str(B.action_docs(cat, act))[:3000]
for q in ('add skeleton socket', 'set skeleton socket transform', 'set blendspace axis', 'move blendspace sample', 'set blendspace sample animation',
          'create montage', 'create anim slot', 'get blendspace info', 'add variable', 'disconnect pins', 'set anim node property'):
    try:
        found = json.loads(B.search_actions(q), strict=False)
        out['search ' + q] = [(r.get('action'), r.get('category'), r.get('params')) for r in found.get('results', [])][:4]
    except Exception as e:
        out['search ' + q] = str(e)
GUN = '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/LFH18/BP_TW_Sfh18'
for q in ('SetupRailRocketWeapon', 'Make InitWeaponStateRailRocket', 'Make RailRocketWeaponSettings', 'Make RocketWeaponSettings', 'Make Array',
          'Make LaunchEffectSettings', 'Make DestroySpawnActor'):
    out['discover ' + q] = str(B.dispatch('blueprint', 'discover_nodes', json.dumps(dict(query=q, blueprint_path=GUN))))[:1500]
open(OUT + 'actions.json', 'w', encoding='utf-8').write(json.dumps(out, indent=1))
bp = unreal.load_asset('/Game/RTS_Survival/Blueprints/Squads/SquadUnits/AnimBp_SquadUnit')
cdo = unreal.get_default_object(bp.generated_class())
crew = {}
for name in dir(cdo):
    if name.startswith('_'):
        continue
    try:
        v = cdo.get_editor_property(name)
    except Exception:
        continue
    if hasattr(v, 'export_text'):
        t = v.export_text()
        if 'Squad_Ger_SFH18' in t or 'Squad_Ger_LefH18' in t:
            crew[name] = t
    elif isinstance(v, (unreal.Array, unreal.Map)):
        t = str([x.export_text() if hasattr(x, 'export_text') else str(x) for x in v])
        if 'SFH18' in t.upper():
            crew[name] = t
open(OUT + 'squad_anim_crew.json', 'w', encoding='utf-8').write(json.dumps(crew, indent=1))
info = {}
for p in ('Soviet/ML20_152MM/WeaponAnims/AO_ML20', 'LFH18/WeaponAnim/AO_SFH18'):
    info[p] = json.loads(B.dispatch('animation', 'get_blendspace_info', json.dumps(dict(blendspace_path='/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/' + p))), strict=False)
for p in ('Settings/SuperHeavyCaliber/SC_SuperHeavyCaliber_Launch', 'Settings/MediumCaliber/SC_MediumCaliber_Launch'):
    c = unreal.load_asset('/Game/RTS_Survival/Sounds/' + p)
    info[p] = c.get_editor_property('concurrency').export_text()
open(OUT + 'probe_misc.json', 'w', encoding='utf-8').write(json.dumps(info, indent=1))
unreal.log_warning('NW_PROBE done ' + ','.join(crew))
