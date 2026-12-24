"""Headless: Blueprints whose event graph sets a slot material again when construction finishes; those pins get the band
copy too. Run after ue_set_blueprints.py. Safe to re-run.
args: --report=<json>. Keep the BpGeneratorUltimate plugin enabled for this run (unreal.UECPScriptBridge)."""
import json
import sys

import unreal

BAND = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/TeamBand/'
# (Blueprint, slot the SetMaterial node writes, material it wrote, band copy)
PINS = [('/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBunkers/Rus_BXP_GuardTowerMG_Soviet', '2',
         'M_container_Soviet', BAND + 'MI_TB_M_container_Soviet_790_826')]


def act(action, **params):
    return json.loads(unreal.UECPScriptBridge.dispatch('blueprint', action, json.dumps(params)), strict=False)


def set_material_nodes(blueprint):
    answer = act('get_blueprint_graph', blueprint_path=blueprint, graph_name='EventGraph', detail='full', include_unconnected_pins=True)
    nodes = answer.get('nodes') or answer.get('data', {}).get('nodes') or []
    if not nodes:
        raise RuntimeError('no nodes: ' + json.dumps(answer)[:600])
    return [(n, {p['name']: p for p in n['pins']}) for n in nodes
            if {'ElementIndex', 'Material'} <= {p['name'] for p in n.get('pins', [])}]


def pin_value(pin):
    return str(pin.get('default_object') or pin.get('default_value') or pin.get('default') or '')


report = {'errors': [], 'pins': []}
try:
    for blueprint, slot, before, band in PINS:
        band_object = band + '.' + band.rsplit('/', 1)[1]
        hits = [(n, p) for n, p in set_material_nodes(blueprint) if pin_value(p['ElementIndex']) == slot]
        if len(hits) != 1:
            raise RuntimeError('%d SetMaterial nodes for slot %s in %s' % (len(hits), slot, blueprint))
        node, pins = hits[0]
        shown = pin_value(pins['Material'])
        if band_object not in shown:
            if before not in shown:
                raise RuntimeError('unexpected material on the pin: ' + json.dumps(pins['Material'])[:400])
            act('set_pin_default', blueprint_path=blueprint, graph_name='EventGraph', node_id=node['id'],
                pin_name='Material', value=band_object)
        asset = unreal.load_asset(blueprint)
        unreal.BlueprintEditorLibrary.compile_blueprint(asset)
        now = [pin_value(p['Material']) for n, p in set_material_nodes(blueprint) if n['id'] == node['id']]
        if not now or band_object not in now[0]:
            raise RuntimeError('the pin did not take the band copy: %s' % now)
        saved = unreal.EditorAssetLibrary.save_asset(blueprint, only_if_is_dirty=False)
        report['pins'].append([blueprint, shown, now[0], saved])
        if not saved:
            report['errors'].append('not saved: ' + blueprint)
except Exception as error:  # noqa: BLE001 - the report is all the caller sees
    report['errors'].append(repr(error))
out = [a.split('=', 1)[1] for a in sys.argv if a.startswith('--report=')][0]
with open(out, 'w') as f:
    json.dump(report, f, indent=1)
