"""Rendered throwaway editor: NomadicDeploy ue_verify.py on the five wall platform deploy meshes, re-run every 10 s
until every slot's shaders finished (max 15 min). Result lines 'WPVERIFY' in the log, then quits.
  UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject -ExecCmds="py <this>" -unattended -nosplash -NoLiveCoding"""
import io
import contextlib

import unreal

VERIFY = 'D:/UE5Projects/RTS_Survival/Source/Tools/NomadicDeploy/ue_verify.py'
MESH = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/BxpDeploy/BxpWallPlatform_%s/SM_BxpWallPlatform_%s_Deploy'
S = {'t': 0.0, 'next': 20.0, 'left': list('ABCDE')}


def run(d):
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        exec(open(VERIFY, encoding='utf-8').read(), {'DEPLOY_MESH': MESH % (d, d), 'unreal': unreal, '__name__': 'v'})
    return out.getvalue()


def tick(delta):
    S['t'] += delta
    if S['t'] < S['next']:
        return
    S['next'] = S['t'] + 10.0
    for d in list(S['left']):
        text = run(d)
        if 'SUMMARY finished=1' in text or S['t'] > 900.0:
            S['left'].remove(d)
            for line in text.splitlines():
                if line.startswith(('slot', 'SUMMARY', 'uv sets')):
                    unreal.log('WPVERIFY %s %s' % (d, line))
    if not S['left']:
        unreal.log('WPVERIFY done t=%.0f' % S['t'])
        unreal.unregister_slate_post_tick_callback(S['h'])
        unreal.SystemLibrary.quit_editor()


S['h'] = unreal.register_slate_post_tick_callback(tick)
