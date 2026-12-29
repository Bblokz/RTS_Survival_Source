#!/bin/bash
# One turn on the graphics card for the light in the cracks: trial | live = first build the trial copies (trial only), then the game with views_cracks.txt.
# usage: run_locked.py gpu pd-look --debuggame -- bash cracks_job.sh <run name> [trial]
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/PurpleDeathGrowth; L=$R/Saved/Paris/death2/look; OUT=$L/runs/$1; mkdir -p $OUT
UE=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe
export PATH=/usr/bin:/mingw64/bin:$PATH MSYS_NO_PATHCONV=1
if [ "$2" = trial ]; then
  S=$(powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r'); echo "status $S"; [ "$S" = HANDS_OFF ] && exit 1
  PD_CRACK=trial timeout 900 $UE $R/RTS_Survival.uproject -run=pythonscript -script=$T/build_crack_light.py -unattended -nosplash -nullrhi -nosound -NoLiveCoding -AllowCommandletRendering -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$OUT.assets.log > /dev/null 2>&1
  grep -aE "PDCRACK|LogPython: Error|Failed to compile|error X" $OUT.assets.log | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-300
  grep -aq "PDCRACK_DONE live=False fails=0" $OUT.assets.log || { echo "no trial, no game"; exit 1; }
fi
timeout 1500 $UE $R/RTS_Survival.uproject /Game/RTS_Survival/Maps/COOP/Coop_Paris -game -unattended -nosound -nosplash -NoLiveCoding -RenderOffscreen -windowed -ResX=1920 -ResY=1080 -ForceRes \
  -DisablePlugins=Fab,BpGeneratorUltimate -benchmark -fps=30 "-ExecCmds=r.VSync 0, t.MaxFPS 0, r.SetRes 1920x1080w, r.ProfileGPU.ShowUI 0" -PurpleDeathScript=$T/wet/${VIEWS:-views_cracks.txt} -PurpleDeathOut=$OUT -abslog=$OUT.log > /dev/null 2>&1
echo "game exit $?"; ls $OUT | wc -l
grep -aE "PD_SWAP|PD_LIGHT|LogPython: Error|Failed to compile Mat|Fatal error" $OUT.log | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-240 | sort | uniq -c | head -20
