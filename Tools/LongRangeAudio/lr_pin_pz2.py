"""Retry for lr_build.py: repoint only Ger_Turret_PZ_II_F (its save failed once with a locked file)."""
import json, time
import unreal
BP = '/Game/RTS_Survival/Blueprints/Turrets/German/Light/PZII_Turret/Ger_Turret_PZ_II_F'
F = '/Game/RTS_Survival/Sounds/WeaponSounds/LongRangeDemo/'
def bridge(cat, action, **p):
    raw = unreal.UECPScriptBridge.dispatch(cat, action, json.dumps(p)); d = json.loads(raw, strict=False)
    if d.get('ok') is False or d.get('error'): raise RuntimeError(raw[:600])
    return d
g = bridge('blueprint', 'get_blueprint_graph', blueprint_path=BP, graph_name='EventGraph', search='Make Weapon VFX', detail='full', include_unconnected_pins=True)
hits = [n['id'] for n in g['nodes'] for p in n['pins'] if p['name'] == 'LaunchSound' and ('20MM_Auto' in str(p.get('default')) or 'S_LR_PzII_20mm' in str(p.get('default')))]
assert len(hits) == 1, hits
bridge('blueprint', 'set_pin_default', blueprint_path=BP, graph_name='EventGraph', node_id=hits[0], pin_name='LaunchSound', value=F + 'S_LR_PzII_20mm.S_LR_PzII_20mm')
bridge('blueprint', 'set_pin_default', blueprint_path=BP, graph_name='EventGraph', node_id=hits[0], pin_name='LaunchAttenuation', value=F + 'Att_LR_SmallCaliber_Launch.Att_LR_SmallCaliber_Launch')
c = bridge('blueprint', 'compile_blueprint', blueprint_path=BP)
assert not c.get('error_count'), c
ok = False
for i in range(10):
    if unreal.EditorAssetLibrary.save_asset(BP, only_if_is_dirty=False):
        ok = True; break
    time.sleep(3)
unreal.log_warning('LR_PZ2 saved=%s' % ok)
