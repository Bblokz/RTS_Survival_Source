"""Long-range weapon audio demo, step 4 (WRITES Content): BP_SoundRangeEmitter for the UT_SoundRange test map.

Headless:  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -nullrhi
           -DisablePlugins=Fab          (keep BpGeneratorUltimate/UECP: graphs go through unreal.UECPScriptBridge)

The emitter fires one weapon's launch sound exactly like UWeaponState::CreateLaunchVfx does
(GameplayStatics.PlaySoundAtLocation with the weapon's cue + LaunchAttenuation + LaunchConcurrency), in bursts:
ShotsPerBurst shots ShotInterval apart, then BurstPause (x0.75-1.3) and again. Old* = the original cue/attenuation.
Console (PIE / -game, dev builds):  ke * ToggleOldNew | ke * SoundOld | ke * SoundNew | ke * Solo Kar98 | ke * Solo All
Report: Saved/LongRangeAudio/emitter.json
"""
import json

import unreal

HELPERS = '/Game/RTS_Survival/Maps/UnitTests/UT_SoundRange_Helpers'
BP = HELPERS + '/BP_SoundRangeEmitter'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/emitter.json'
report = {'steps': [], 'errors': []}


def log(label, result=None):
    text = json.dumps(result, default=str)[:3000] if result is not None else ''
    ok = (not isinstance(result, dict)) or (result.get('ok') is not False and not result.get('error'))
    report['steps'].append('%s %s %s' % ('OK ' if ok else 'ERR', label, '' if ok else text))
    if not ok:
        report['errors'].append(label + ' ' + text)
    unreal.log_warning('LR_EMIT %s %s' % (label, 'ok' if ok else text[:800]))
    return result


def ub(action, args, cat='blueprint'):
    raw = unreal.UECPScriptBridge.dispatch(cat, action, json.dumps(args))
    try:
        return json.loads(raw, strict=False)
    except Exception:  # noqa: BLE001
        return {'raw': raw}


VARS = [  # name, type, sub_type, tooltip
    ('WeaponName', 'string', None, 'Name used by "ke * Solo <Name>".'),
    ('NewSound', 'object', 'SoundBase', 'Long-range demo cue (LongRangeDemo folder).'),
    ('NewAttenuation', 'object', 'SoundAttenuation', 'Long-range demo attenuation.'),
    ('OldSound', 'object', 'SoundBase', 'Original cue for A/B.'),
    ('OldAttenuation', 'object', 'SoundAttenuation', 'Original shared attenuation for A/B.'),
    ('Concurrency', 'object', 'SoundConcurrency', 'Same LaunchConcurrency as the weapon.'),
    ('ShotsPerBurst', 'int', None, 'Shots per burst (1 = single shots).'),
    ('ShotInterval', 'float', None, 'Seconds between shots inside a burst.'),
    ('BurstPause', 'float', None, 'Seconds between bursts (randomised x0.75-1.3).'),
    ('StartDelay', 'float', None, 'Seconds before the first burst.'),
    ('bUseOld', 'bool', None, 'Play the original sound instead of the long-range demo sound.'),
    ('bEnabled', 'bool', None, 'Fires when true; "ke * Solo <Name>" sets it.'),
    ('bAnnounce', 'bool', None, 'This emitter prints the OLD/NEW toggles on screen (set on one emitter only).'),
    ('ShotsLeft', 'int', None, 'Runtime counter.'),
]


def play(sound, att):
    return {'op': 'call', 'func': 'GameplayStatics.PlaySoundAtLocation',
            'args': {'WorldContextObject': '$self', 'Sound': sound, 'Location': '$Here',
                     'AttenuationSettings': att, 'ConcurrencySettings': '$Concurrency'}}


def say(text):
    return {'op': 'call', 'func': 'KismetSystemLibrary.PrintString',
            'args': {'WorldContextObject': '$self', 'InString': text, 'Duration': 4.0}}


ANNOUNCE = {'op': 'branch', 'condition': '$bAnnounce', 'then': [
    {'op': 'branch', 'condition': '$bUseOld',
     'then': [say('Sound range: OLD sounds (original cues + attenuation)')],
     'else': [say('Sound range: NEW long-range sounds')]}]}

FUNCS = [
    {'function': 'FireShot', 'body': [
        {'op': 'call', 'func': 'Actor.K2_GetActorLocation', 'as': 'Here'},
        {'op': 'branch', 'condition': '$bUseOld',
         'then': [play('$OldSound', '$OldAttenuation')],
         'else': [play('$NewSound', '$NewAttenuation')]},
        {'op': 'set_var', 'var': 'ShotsLeft', 'value': '=$ShotsLeft - 1'},
        {'op': 'branch', 'condition': '=$ShotsLeft > 0',
         'then': [{'op': 'call', 'func': 'KismetSystemLibrary.K2_SetTimer',
                   'args': {'FunctionName': 'FireShot', 'Time': '$ShotInterval', 'bLooping': False}}],
         'else': [{'op': 'call', 'func': 'KismetMathLibrary.RandomFloatInRange', 'args': {'Min': 0.75, 'Max': 1.3},
                   'as': 'Jitter'},
                  {'op': 'call', 'func': 'KismetSystemLibrary.K2_SetTimer',
                   'args': {'FunctionName': 'StartBurst', 'Time': '=$BurstPause * $Jitter', 'bLooping': False}}]},
    ]},
    {'function': 'StartBurst', 'body': [
        {'op': 'branch', 'condition': '$bEnabled',
         'then': [{'op': 'set_var', 'var': 'ShotsLeft', 'value': '$ShotsPerBurst'},
                  {'op': 'call', 'func': 'Self.FireShot'}],
         'else': [{'op': 'call', 'func': 'KismetSystemLibrary.K2_SetTimer',
                   'args': {'FunctionName': 'StartBurst', 'Time': 0.5, 'bLooping': False}}]},
    ]},
    {'function': 'ToggleOldNew', 'body': [
        {'op': 'call', 'func': 'KismetMathLibrary.Not_PreBool', 'args': {'A': '$bUseOld'}, 'as': 'Flipped'},
        {'op': 'set_var', 'var': 'bUseOld', 'value': '$Flipped'},
        ANNOUNCE,
    ]},
    {'function': 'SoundOld', 'body': [{'op': 'set_var', 'var': 'bUseOld', 'value': True}, ANNOUNCE]},
    {'function': 'SoundNew', 'body': [{'op': 'set_var', 'var': 'bUseOld', 'value': False}, ANNOUNCE]},
    {'function': 'Solo', 'inputs': [{'name': 'Name', 'type': 'string'}], 'body': [
        {'op': 'call', 'func': 'KismetStringLibrary.EqualEqual_StriStri', 'args': {'A': '$Name', 'B': 'All'},
         'as': 'IsAll'},
        {'op': 'call', 'func': 'KismetStringLibrary.EqualEqual_StriStri', 'args': {'A': '$Name', 'B': '$WeaponName'},
         'as': 'IsMe'},
        {'op': 'call', 'func': 'KismetMathLibrary.BooleanOR', 'args': {'A': '$IsAll', 'B': '$IsMe'}, 'as': 'On'},
        {'op': 'set_var', 'var': 'bEnabled', 'value': '$On'},
        {'op': 'branch', 'condition': '$bAnnounce', 'then': [
            {'op': 'call', 'func': 'KismetStringLibrary.Concat_StrStr',
             'args': {'A': 'Sound range: solo ', 'B': '$Name'}, 'as': 'Msg'},
            say('$Msg')]},
    ]},
]
BEGIN_PLAY = [{'op': 'event', 'name': 'ReceiveBeginPlay', 'body': [
    {'op': 'call', 'func': 'KismetSystemLibrary.K2_SetTimer',
     'args': {'FunctionName': 'StartBurst', 'Time': '=$StartDelay + 0.05', 'bLooping': False}}]}]


def create_bp():
    if unreal.EditorAssetLibrary.does_asset_exist(BP):
        unreal.EditorAssetLibrary.delete_asset(BP)
    f = unreal.BlueprintFactory()
    f.set_editor_property('parent_class', unreal.Actor)
    bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset('BP_SoundRangeEmitter', HELPERS, unreal.Blueprint, f)
    sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    handles = sub.k2_gather_subobject_data_for_blueprint(bp)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary

    def add(cls, name):
        params = unreal.AddNewSubobjectParams(parent_handle=handles[0], new_class=cls, blueprint_context=bp)
        handle, fail = sub.add_new_subobject(params)
        sub.rename_subobject(handle, unreal.Text(name))
        return lib.get_object(lib.get_data(handle))

    pole = add(unreal.StaticMeshComponent, 'Marker')
    pole.set_editor_property('static_mesh', unreal.load_asset('/Engine/BasicShapes/Cylinder'))
    pole.set_editor_property('relative_scale3d', unreal.Vector(0.5, 0.5, 6.0))
    pole.set_editor_property('relative_location', unreal.Vector(0, 0, 300))
    pole.set_collision_profile_name('NoCollision')
    pole.set_editor_property('can_ever_affect_navigation', False)
    pole.set_editor_property('cast_shadow', False)
    label = add(unreal.TextRenderComponent, 'Label')
    label.set_editor_property('text', 'Weapon')
    label.set_editor_property('world_size', 450.0)
    label.set_editor_property('horizontal_alignment', unreal.HorizTextAligment.EHTA_CENTER)
    label.set_editor_property('vertical_alignment', unreal.VerticalTextAligment.EVRTA_TEXT_CENTER)
    label.set_editor_property('text_render_color', unreal.Color(255, 220, 60, 255))
    label.set_editor_property('relative_location', unreal.Vector(0, 0, 700))
    label.set_editor_property('relative_rotation', unreal.Rotator(roll=0.0, pitch=90.0, yaw=180.0))
    return bp


def run():
    try:
        create_bp()
        log('compile empty', ub('compile_blueprint', {'blueprint_path': BP}))
        items = []
        for name, typ, sub_type, tip in VARS:
            item = {'variable_name': name, 'variable_type': typ, 'category': 'Sound Range', 'tooltip': tip,
                    'instance_editable': name != 'ShotsLeft'}
            if sub_type:
                item['sub_type'] = sub_type
            items.append(item)
        log('vars', ub('add_variable', {'blueprint_path': BP, 'items': items}))
        log('compile vars', ub('compile_blueprint', {'blueprint_path': BP}))
        for spec in FUNCS:
            log('fn ' + spec['function'], ub('synthesize_graph', dict(spec, blueprint_path=BP)))
        log('begin play', ub('synthesize_graph', {'blueprint_path': BP, 'function': 'EventGraph', 'body': BEGIN_PLAY}))
        compiled = log('compile', ub('compile_blueprint', {'blueprint_path': BP}))
        report['compile'] = compiled
        bp = unreal.load_asset(BP)
        cls = unreal.load_class(None, BP + '.BP_SoundRangeEmitter_C')
        cdo = unreal.get_default_object(cls)
        for key, value in (('ShotsPerBurst', 1), ('ShotInterval', 0.1), ('BurstPause', 3.0), ('StartDelay', 1.0),
                           ('bEnabled', True), ('WeaponName', 'Weapon')):
            cdo.set_editor_property(key, value)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        errors = compiled.get('error_count', compiled.get('errors_count', -1)) if isinstance(compiled, dict) else -1
        report['error_count'] = errors
        for g in ['EventGraph', 'FireShot', 'StartBurst', 'Solo']:
            report['graph_' + g] = ub('get_blueprint_graph', {'blueprint_path': BP, 'graph_name': g,
                                                               'detail': 'summary'})
        if errors == 0 and not report['errors']:
            report['saved'] = unreal.EditorAssetLibrary.save_asset(BP, only_if_is_dirty=False)
        else:
            report['saved'] = False
    except Exception as error:  # noqa: BLE001
        report['errors'].append('exception ' + str(error))
    with open(OUT, 'w') as h:
        json.dump(report, h, indent=1, default=str)
    unreal.log_warning('LR_EMIT done errors=%d saved=%s' % (len(report['errors']), report.get('saved')))


run()
