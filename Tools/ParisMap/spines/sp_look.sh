#!/bin/bash
# Pictures of the spines in Unreal (sp_look.py) in a throwaway editor on RTS_ToCopySmall; no map is ever saved. Holds the gpu slot. run_locked.py gives the editor
# a settings file of its own, so "scalability 3" does not touch the owner's settings.
# usage: SP_TAG=u2 SP_SHOTS=scythe_cut,quill_up bash sp_look.sh        SP_DRY=1: a short run without the graphics card, to test the script
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
KIND=gpu; EXTRA=""; LOG=$R/Saved/Paris/death2/models/look.log
if [ -n "$SP_DRY" ]; then KIND=ue; EXTRA="-nullrhi"; LOG=$R/Saved/Paris/death2/models/look_dry.log; fi
rm -f $LOG
EXE=UnrealEditor-Win64-DebugGame; CONFIG=--debuggame
if [ "$SP_CONFIG" = dev ]; then EXE=UnrealEditor; CONFIG=""; fi          # the Development editor
LOCK="python $R/Source/Tools/ParisMap/run_locked.py $KIND pd-models --wait 900 $CONFIG --"
if [ -n "$SP_INSIDE" ]; then LOCK=""; fi            # sp_run.sh holds the slot already
GUARD=""
if [ -n "$SP_AFTER_CHECK" ]; then                    # queued before the import was done: starts the editor only when import and dry run are good
  export M=$R/Saved/Paris/death2/models
  GUARD="C:/PROGRA~1/Git/usr/bin/bash.exe $R/Source/Tools/ParisMap/spines/sp_after_check.sh"
fi
$LOCK $GUARD python $R/Source/Tools/ParisMap/organisms/limited.py 1800 \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE.exe" $R/RTS_Survival.uproject \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" \
  "-ExecCmds=py $R/Source/Tools/ParisMap/spines/sp_look.py" -unattended -nosplash -NoLiveCoding -deterministicaudio $EXTRA \
  -DisablePlugins=Fab,BpGeneratorUltimate -ResX=1600 -ResY=900 -abslog=$LOG | grep -v "waiting for"
echo "exit=$?"
grep -E "SPLOOK|LogPython: Error|Failed to compile Material|M_PD_(Spine|Organism).*(rror|arning)" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-400 | tail -60

# default grey in the game: must be 0
MINE="M_PD_Spine|MI_PD_(Lancet|Tusk|Scythe|Quill|Needle|Bulge|RootCord|RootKnot|Swallowed)|M_PD_Organism|MF_PD_"
if [ -z "$SP_DRY" ]; then
  grep -aE "Failed to compile|Default Material will be used" "$LOG" | grep -E "$MINE" | cut -c1-300
  echo "materials of the spines that fail to compile: $(grep -aE "Failed to compile|Default Material will be used" "$LOG" | grep -cE "$MINE"); of others: $(grep -aE "Failed to compile|Default Material will be used" "$LOG" | grep -vcE "$MINE")"
  grep -a "SPLOOK compile" "$LOG" | tail -3
fi
