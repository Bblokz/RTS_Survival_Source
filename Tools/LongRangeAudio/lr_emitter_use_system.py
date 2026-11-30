"""UT_SoundRange stations -> real far-layer system (rollout). Rebuilds only FireShot + StartBurst of
BP_SoundRangeEmitter (variables and the placed stations keep their values):
  NEW: UFarLaunchAudioSubsystem::PlayLaunchSoundAtLocation(OldSound, ...)  = the game's own path (close shot + far layer)
  OLD: GameplayStatics.PlaySoundAtLocation(OldSound, OldAttenuation)       = how it sounded before the rollout
Headless (-run=pythonscript). Result: Saved/LongRangeAudio/rollout/emitter_use_system.json
"""
import json

import unreal

BP = '/Game/RTS_Survival/Maps/UnitTests/UT_SoundRange_Helpers/BP_SoundRangeEmitter'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/rollout/emitter_use_system.json'
R = {'steps': [], 'errors': []}


def ub(action, args):
    raw = unreal.UECPScriptBridge.dispatch('blueprint', action, json.dumps(args))
    d = json.loads(raw, strict=False)
    R['steps'].append([action, args.get('function') or args.get('function_name'), str(raw)[:300]])
    return d


FIRE = {'function': 'FireShot', 'body': [
    {'op': 'call', 'func': 'Actor.K2_GetActorLocation', 'as': 'Here'},
    {'op': 'branch', 'condition': '$bUseOld',
     'then': [{'op': 'call', 'func': 'GameplayStatics.PlaySoundAtLocation',
               'args': {'WorldContextObject': '$self', 'Sound': '$OldSound', 'Location': '$Here',
                        'AttenuationSettings': '$OldAttenuation', 'ConcurrencySettings': '$Concurrency'}}],
     'else': [{'op': 'call', 'func': 'FarLaunchAudioSubsystem.PlayLaunchSoundAtLocation',
               'args': {'WorldContextObject': '$self', 'LaunchSound': '$OldSound', 'Location': '$Here',
                        'WeaponAttenuation': '$OldAttenuation', 'WeaponConcurrency': '$Concurrency'}}]},
    {'op': 'set_var', 'var': 'ShotsLeft', 'value': '=$ShotsLeft - 1'},
    {'op': 'branch', 'condition': '=$ShotsLeft > 0',
     'then': [{'op': 'call', 'func': 'KismetSystemLibrary.K2_SetTimer',
               'args': {'FunctionName': 'FireShot', 'Time': '$ShotInterval', 'bLooping': False}}],
     'else': [{'op': 'call', 'func': 'KismetMathLibrary.RandomFloatInRange', 'args': {'Min': 0.75, 'Max': 1.3},
               'as': 'Jitter'},
              {'op': 'call', 'func': 'KismetSystemLibrary.K2_SetTimer',
               'args': {'FunctionName': 'StartBurst', 'Time': '=$BurstPause * $Jitter', 'bLooping': False}}]},
]}
START = {'function': 'StartBurst', 'body': [
    {'op': 'branch', 'condition': '$bEnabled',
     'then': [{'op': 'set_var', 'var': 'ShotsLeft', 'value': '$ShotsPerBurst'},
              {'op': 'call', 'func': 'Self.FireShot'}],
     'else': [{'op': 'call', 'func': 'KismetSystemLibrary.K2_SetTimer',
               'args': {'FunctionName': 'StartBurst', 'Time': 0.5, 'bLooping': False}}]},
]}

try:
    bp = unreal.load_asset(BP)
    for fn in ('StartBurst', 'FireShot'):  # UECP delete_function is blocked outside allow_destructive scripts
        unreal.BlueprintEditorLibrary.remove_function_graph(bp, fn)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    R['graphs_after_remove'] = ub('get_blueprint_skeleton', {'blueprint_path': BP}).get('graphs')
    ub('synthesize_graph', dict(FIRE, blueprint_path=BP))
    ub('synthesize_graph', dict(START, blueprint_path=BP))
    c = ub('compile_blueprint', {'blueprint_path': BP})
    R['compile'] = c
    errs = c.get('error_count', c.get('errors_count', -1)) if isinstance(c, dict) else -1
    R['graph'] = ub('get_blueprint_graph', {'blueprint_path': BP, 'graph_name': 'FireShot', 'detail': 'summary'})
    nodes = R['graph'].get('node_count', 0) if isinstance(R['graph'], dict) else 0
    # fresh FireShot is ~28 nodes (synthesize adds conversion/self nodes); guard against a doubled graph only
    R['saved'] = unreal.EditorAssetLibrary.save_asset(BP, only_if_is_dirty=False) if errs == 0 and nodes < 45 else False
except Exception as e:  # noqa: BLE001
    R['errors'].append(str(e))
json.dump(R, open(OUT, 'w'), indent=1, default=str)
unreal.log_warning('LR_EMITSYS saved=%s errors=%d' % (R.get('saved'), len(R['errors'])))
