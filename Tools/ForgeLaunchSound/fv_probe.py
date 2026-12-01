"""Read-only probe for the Forge launch-sound hookup: UECP actions for inherited component properties / graph splicing,
the AddBehaviour nodes in the four Forge vehicle graphs, the BehaviourComp template they inherit, the
BehWeaponOverwriteVFX Python property names, and the far-cue / DA entries of the three original launch cues.
Writes Saved/ForgeLaunchSound/probe.json."""
import json

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/ForgeLaunchSound/probe.json'
V = '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/'
VEHICLES = [V + 'Rus_Light/BT-7/Rus_Vehicle_BT-7-4_Soviet', V + 'Rus_Heavy/KV1/Rus_Vehicle_KV-1_L11_Soviet',
            V + 'Rus_Heavy/KV1/Siege/Rus_Vehicle_KV1_L11_Soviet_Siege', V + 'Rus_Medium/SU85/Rus_Vehicle_Su85_Soviet']
CUES = ['/Game/RTS_Survival/Sounds/WeaponSounds/MediumCaliber/76MM_SmallBarrel/S_FireWeapon_Rus76_SmallBarrel',
        '/Game/RTS_Survival/Sounds/WeaponSounds/MediumCaliber/76MM_L11_KV1/Cue_KV1_L11_76mm',
        '/Game/RTS_Survival/Sounds/WeaponSounds/MediumCaliber/76mmZIS/S_FireWeapon_Su85']
result = {}
bridge = unreal.UECPScriptBridge


def js(raw):
    try:
        return json.loads(raw, strict=False)
    except Exception:  # noqa: BLE001
        return raw


for query in ('component property', 'inherited component', 'splice', 'insert node', 'add behaviour'):
    found = js(bridge.search_actions(query))
    result['search_' + query] = [(r.get('action'), r.get('category'), r.get('params')) for r in found.get('results', [])] \
        if isinstance(found, dict) else found
for action in ('splice_graph', 'place_node', 'connect_pins'):
    result['docs_' + action] = js(bridge.action_docs('blueprint', action))

for path in VEHICLES:
    entry = {}
    graph = js(bridge.dispatch('blueprint', 'get_blueprint_graph', json.dumps(dict(
        blueprint_path=path, graph_name='EventGraph', detail='full', include_unconnected_pins=True))))
    nodes = graph.get('nodes', []) if isinstance(graph, dict) else []
    entry['add_behaviour_nodes'] = [n for n in nodes if 'AddBehaviour' in json.dumps(n)]
    entry['node_titles'] = [n.get('title') for n in nodes][:60]
    bp = unreal.load_asset(path)
    cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(bp))
    comps = [c.get_name() + ':' + c.get_class().get_name() for c in cdo.get_components_by_class(unreal.ActorComponent)]
    entry['cdo_components'] = comps
    sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    handles = sub.k2_gather_subobject_data_for_blueprint(bp)
    templates = []
    for handle in handles:
        data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
        obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(data)
        if obj and 'Behaviour' in obj.get_class().get_name():
            row = dict(name=obj.get_name(), cls=obj.get_class().get_name(), outer=str(obj.get_outer()),
                       inherited=unreal.SubobjectDataBlueprintFunctionLibrary.is_inherited_component(data))
            if isinstance(obj, unreal.BehaviourComp):
                row['starting'] = str(obj.get_editor_property('starting_behaviours'))
            templates.append(row)
    entry['behaviour_templates'] = templates
    result[path.split('/')[-1]] = entry

try:
    cls = unreal.BehWeaponOverwriteVFX
    settings = unreal.BehWeaponVfxOverrideSettings()
    result['vfx_settings_fields'] = [p for p in dir(settings) if not p.startswith('_')][:80]
    cdo = unreal.get_default_object(cls)
    result['beh_cdo_fields'] = {k: str(cdo.get_editor_property(k)) for k in (
        'weapon_names_to_apply_to', 'minimal_weapon_calibre_to_apply_to', 'behaviour_life_time')
        if True}
except Exception as error:  # noqa: BLE001
    result['beh_error'] = str(error)
try:
    apcr = unreal.load_asset('/Game/RTS_Survival/Blueprints/Behaviours/Weapon/Permanent/BP_Beh_Permanent_SetAPCRShells')
    apcr_cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(apcr))
    result['apcr_cdo'] = {k: str(apcr_cdo.get_editor_property(k)) for k in (
        'behaviour_life_time', 'behaviour_icon', 'm_title_text', 'm_display_text', 'weapon_names_to_apply_to')}
except Exception as error:  # noqa: BLE001
    result['apcr_error'] = str(error)

da = unreal.load_asset('/Game/RTS_Survival/Sounds/WeaponSounds/FarLayers/DA_FarLaunchAudio')
layers = da.get_editor_property('far_layers_by_launch_sound')
for path in CUES:
    cue = unreal.load_asset(path)
    if cue is None:
        result['cue_missing_' + path] = True
        continue
    entry = layers.get(cue) if hasattr(layers, 'get') else None
    if entry is None:
        for key in layers.keys():
            if key and key.get_path_name().split('.')[0] == path:
                entry = layers[key]
    result['da_' + path.split('/')[-1]] = {f: str(entry.get_editor_property(f)) for f in (
        'far_sound', 'size_class', 'loudness_group', 'measured_shot_level_db', 'default_calibre_mm',
        'level_offset_db')} if entry else None
    result['cue_' + path.split('/')[-1]] = dict(volume=cue.get_editor_property('volume_multiplier'),
                                                 sound_class=str(cue.get_editor_property('sound_class_object')))
with open(OUT, 'w') as handle:
    json.dump(result, handle, indent=1, default=str)
unreal.log_warning('FV_PROBE done')
