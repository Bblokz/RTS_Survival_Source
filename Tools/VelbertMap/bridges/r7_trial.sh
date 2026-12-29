#!/bin/bash
# sh r7_trial.sh : the map layer (the timber is installed since round 7) into Velbert/BridgesTrial, which no map uses, and onto the own map copy Scratch/Bridges_MiniMapPlate. Headless, Development lane, one slot.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/VelbertMap; L=V:/RR_Velbert/bridges/logs; E=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe
export BRG_HOME=/Game/RTS_Survival/Blueprints/Environment/Velbert/BridgesTrial
if [ "$1" != inside ]; then python $T/run_locked.py ue vel-bridges --wait 240 -- sh "$0" inside > $L/r7_trial_lock.log 2>&1; echo "exit $?"; tail -n 3 $L/r7_trial_lock.log; exit; fi
rm -f $L/r7_trial_?.log
run() { $E $R/RTS_Survival.uproject -run=pythonscript -script=$1 -unattended -nosplash -nosound -nullrhi -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$L/r7_trial_$2.log > /dev/null 2>&1; grep -aE "VELB|VELMM|Traceback|LogPython: Error|Error saving" $L/r7_trial_$2.log | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-300; }
run $T/bridges/mm_build.py 2
cp $R/Content/RTS_Survival/Maps/GerMissions/Ger_Velbert.umap $R/Content/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/Bridges_MiniMapPlate.umap
MM_COPY=place run $T/bridges/mm_build.py 3
