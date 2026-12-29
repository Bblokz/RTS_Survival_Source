#!/bin/sh
# run_climbable_swap_apply.sh <sp|coop> <trial|real> [finish]: both stages of climbable_swap_apply.py; with "finish" only the second.
# Back up the maps first. Start through ParisMap/run_locked.py ue <owner>. Nobody else may be about to save the map.
export MSYS_NO_PATHCONV=1 CLIMB_MAP=$1 CLIMB_RUN=$2
R=D:/UE5Projects/RTS_Survival; W=$R/Saved/Berlin/climb/swap; mkdir -p $W; E=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64
PY=${CLIMB_PY:-$R/Source/Tools/BerlinMap/ruinkit/climbable_swap_apply.py}; REST="-nullrhi -unattended -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate"
case $1$2 in *trial) M=/Game/RTS_Survival/Maps/COOP/TMP_ClimbSwap_$1;; spreal) M=/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin;; coopreal) M=/Game/RTS_Survival/Maps/COOP/Coop_Berlin;; *) exit 2;; esac
said() { grep -E "CLIMB_APPLY|LogPython: Error|Fatal error" $1 | cut -c1-400; }
if [ "$3" != finish ]; then
  export CLIMB_STAGE=place; rm -f $W/place_$1_$2.json $W/finish_$1_$2.json
  timeout 600 $E/UnrealEditor-Cmd.exe $R/RTS_Survival.uproject -run=pythonscript -script=$PY $REST -abslog=$W/place_$1_$2.log > /dev/null 2>&1
  said $W/place_$1_$2.log; grep -q '"saved": true' $W/place_$1_$2.json || { echo "exit: placing failed"; exit 1; }
fi
export CLIMB_STAGE=finish
timeout 900 $E/UnrealEditor.exe $R/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=$M" \
  "-ini:EditorPerProjectUserSettings:[/Script/UnrealEd.EditorLoadingSavingSettings]:bAutoSaveEnable=False" "-ExecCmds=py $PY" $REST -abslog=$W/finish_$1_$2.log > /dev/null 2>&1
said $W/finish_$1_$2.log; echo "exit: $1 $2 done"
