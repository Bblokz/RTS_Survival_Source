#!/bin/bash
# pics.sh   one picture batch of the living things (gpu slot, DebugGame); saves nothing. Env SHOTS, see pics.py.
export MSYS_NO_PATHCONV=1
W=V:/RR_Velbert/living/test/wait_round5; M=D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Maps/GerMissions/Ger_Velbert.umap
while [ -e $W ] && { [ $M -ot $W ] || [ $(( $(date +%s) - $(date -r $M +%s) )) -lt 60 ]; }; do sleep 20; done      # outside every slot: not on the map while terrain saves the next round
R=D:/UE5Projects/RTS_Survival; L=V:/RR_Velbert/living/logs
EXE=UnrealEditor-Win64-DebugGame.exe; CFG=--debuggame; [ "$VEL_DEV" ] && { EXE=UnrealEditor.exe; CFG=; }      # VEL_DEV=1: Development; VEL_LIV_TRIAL=1: what stands ready for the next window
python $R/Source/Tools/VelbertMap/run_locked.py gpu vel-living $CFG -- "$(cygpath -m "$(command -v bash)")" $R/Source/Tools/VelbertMap/living/oncopy.sh \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" $R/RTS_Survival.uproject "-ExecCmds=py $R/Source/Tools/VelbertMap/living/pics.py" \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" -unattended -nosplash -NoLiveCoding -NoSound \
  -DisablePlugins=Fab,BpGeneratorUltimate -ResX=1600 -ResY=900 -abslog=$L/pics.log > $L/pics.lock.log 2>&1
echo "exit $?"
grep -E "VELLIV|LogPython: Error|Traceback|Fatal error|Failed to compile Material" $L/pics.log | cut -c1-900 | tail -30
