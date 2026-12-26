#!/bin/bash
# Pictures of the bodies in Unreal (po_look.py) in a throwaway editor on RTS_ToCopySmall; no map is ever saved. Holds the gpu slot.
# usage: PO_TAG=u2 PO_SHOTS=nests,heart bash po_look.sh        PO_DRY=1: a short run without the graphics card, to test the script
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
KIND=gpu; EXTRA=""; LOG=$R/Saved/Paris/organisms/look.log
if [ -n "$PO_DRY" ]; then KIND=ue; EXTRA="-nullrhi"; LOG=$R/Saved/Paris/organisms/look_dry.log; fi
rm -f $LOG
python $R/Source/Tools/ParisMap/run_locked.py $KIND paris-organisms --wait 90 --debuggame -- python $R/Source/Tools/ParisMap/organisms/limited.py 600 \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe" $R/RTS_Survival.uproject \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" \
  "-ExecCmds=py $R/Source/Tools/ParisMap/organisms/po_look.py" -unattended -nosplash -NoLiveCoding -deterministicaudio $EXTRA \
  -DisablePlugins=Fab,BpGeneratorUltimate -ResX=1600 -ResY=900 -abslog=$LOG | grep -v "waiting for"
echo "exit=$?"
grep -E "POLOOK|LogPython: Error|Failed to compile Material|M_PD_Organism.*(rror|arning)" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | grep -v "^LogInit" | cut -c1-400 | tail -60
