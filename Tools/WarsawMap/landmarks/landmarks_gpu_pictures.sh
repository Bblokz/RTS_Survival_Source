#!/bin/bash
# landmarks_gpu_pictures.sh: the landmarks on Ger_Warschau in the running game with clouds, then after damage. One game, nothing is saved, at most 8 minutes.
#   python ../run_locked.py gpu landmarks -- "C:/Program Files/Git/usr/bin/bash.exe" D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/landmarks/landmarks_gpu_pictures.sh
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; H=$R/Source/Tools/WarsawMap/landmarks; PY=E:/Python11/python.exe
rm -f $R/Saved/PerfAudit/Shots/WAR_LMK_view*
export V="ShowFlag.PostProcessMaterial 0" VIEWS="$($PY $H/landmarks_game_views.py views)" N="$($PY $H/landmarks_game_views.py count)" H R
$PY - <<'P'
import os, subprocess, time
e = os.environ
v = e['V']                                  # no fog of war; the first of the pictures per camera only warms up, the third step may do the damage
c = ['D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe', e['R'] + '/RTS_Survival.uproject', '/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau', '-game', '-unattended', '-nosound',
     '-nosplash', '-NoLiveCoding', '-RenderOffscreen', '-windowed', '-ResX=1600', '-ResY=900', '-NoLoadingScreen', '-DisablePlugins=Fab,BpGeneratorUltimate',
     '-ExecCmds=r.SetRes 1600x900w, r.VSync 0, t.MaxFPS 30, scalability 3', '-PerfProbe', '-PerfProbeName=WAR_LMK', '-PerfProbeViews=' + e['VIEWS'],
     '-PerfProbeVariants=%s|%s|py %s/landmarks_game_damage.py %s' % (v, v, e['H'], e['N']), '-PerfProbeFov=90', '-PerfProbeRepeats=1', '-PerfProbeWarmup=45', '-PerfProbeFrames=15',
     '-abslog=' + e['R'] + '/Saved/Logs/PerfProbe_WAR_LMK.log']
t = time.time()
p = subprocess.Popen(c)
try:
    print('game exit', p.wait(450), 'after %d s' % (time.time() - t))
except subprocess.TimeoutExpired:
    subprocess.run(['taskkill', '/F', '/T', '/PID', str(p.pid)])
    print('stopped after 450 s')
P
grep -a "WLMG" $R/Saved/Logs/PerfProbe_WAR_LMK.log | sed 's/.*WLMG //'
$PY $H/landmarks_game_views.py sheet
