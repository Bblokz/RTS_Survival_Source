#!/bin/sh
# run_climbable_map_play.sh </Game/... map> <name>: climbable_map_play.py in the running game, without graphics unless CLIMB_EXTRA says so. Through ParisMap/run_locked.py ue <owner>.
export MSYS_NO_PATHCONV=1 CLIMB_NAME=$2 CLIMB_WORLD=${1##*/}
R=D:/UE5Projects/RTS_Survival; W=$R/Saved/Berlin/climb/swap; mkdir -p $W; rm -f $W/play_$2.json
timeout 600 D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe $R/RTS_Survival.uproject $1 -game -unattended -nosplash ${CLIMB_EXTRA:--nullrhi} -nosound \
  -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate "-LogCmds=LogRTSSquadUnitCover Verbose" "-ExecCmds=py $R/Source/Tools/BerlinMap/ruinkit/${CLIMB_PY:-climbable_map_play.py}" -abslog=$W/play_$2.log > /dev/null 2>&1
grep -E "CLIMB_PLAY|LogPython: Error|Fatal error" $W/play_$2.log | cut -c1-420; [ -f $W/play_$2.json ] || echo "NO RESULT for $2"
