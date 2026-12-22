"""Lists the Nebelwerfer under Support Weapons of Breakthrough and Strike Division on the faction selection screen (rows are
appended, everything else must stay byte-equal) and dumps the crew montage tables of AnimBp_SquadUnit."""
import sys
sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/Nebelwerfer')
from nw_common import *  # noqa: F403

MENU = '/Game/RTS_Survival/FactionSelection/UI/BP_W_FactionSelectionMenu'
CREW = '/Game/RTS_Survival/Blueprints/Squads/SquadUnits/AnimBp_SquadUnit'
ROW = '(SquadSubtype=%s)' % SUBTYPE

try:
    bp = unreal.load_asset(MENU)
    cdo = cdo_of(bp)
    changed = False
    for prop in ('m_ger_breakthrough_setting', 'm_ger_thermo_korps_setting'):
        setting = cdo.get_editor_property(prop)
        before = setting.export_text()
        if SUBTYPE in before:
            log(prop, 'already lists it')
            continue
        head, tail = before.split('SupportWeapons=(', 1)
        end = tail.index('))') + 1
        after = head + 'SupportWeapons=(' + tail[:end] + ',' + ROW + tail[end:]
        fresh = type(setting)()
        fresh.import_text(after)
        bp.modify()
        cdo.set_editor_property(prop, fresh)
        got = cdo.get_editor_property(prop).export_text()
        if got != after:
            raise RuntimeError(prop + ' did not take the text')
        log(prop, got[got.index('SupportWeapons'):][:260])
        changed = True
    if changed:
        save(MENU)
except Exception as error:
    fail('menu', error)

cdo = cdo_of(unreal.load_asset(CREW))
for prop in ('team_weapon_crew_montages', 'team_weapon_crew_transition_montages'):
    text = cdo.get_editor_property(prop).export_text()
    open(PROJECT + 'Saved/Nebelwerfer/dump/%s.txt' % prop, 'w', encoding='utf-8').write(text)
    log(prop, len(text))
finish('MENU')
