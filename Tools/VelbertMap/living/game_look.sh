#!/bin/bash
# game_look.sh   game_look.py in the running game on my own copy of the map (gpu slot; Development with VEL_DEV=1). NULL=1: without graphics in an ue slot, only to find mistakes in the script.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; L=V:/RR_Velbert/living/logs/game_look${NULL:+_null}; EXE=UnrealEditor-Win64-DebugGame.exe; CFG=--debuggame; [ "$VEL_DEV" ] && { EXE=UnrealEditor.exe; CFG=; }
SLOT=gpu; RHI=; [ "$NULL" ] && { SLOT=ue; RHI=-nullrhi; }
python $R/Source/Tools/VelbertMap/run_locked.py $SLOT vel-living ${WAIT:+--wait $WAIT} $CFG -- "$(cygpath -m "$(command -v bash)")" $R/Source/Tools/VelbertMap/living/oncopy.sh \
  timeout 900 "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" $R/RTS_Survival.uproject /Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/Living_Scratch \
  -game -windowed -ResX=1600 -ResY=900 -unattended -nosplash -nosound -NoLiveCoding $RHI -DisablePlugins=Fab,BpGeneratorUltimate "-ExecCmds=scalability 3,py $R/Source/Tools/VelbertMap/living/game_look.py" -abslog=$L.log > $L.lock.log 2>&1
echo "exit $?"; grep -E "VELLIV|LogPython: Error|Fatal error" $L.log | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-330
