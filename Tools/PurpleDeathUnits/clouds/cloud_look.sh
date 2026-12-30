#!/bin/bash
# One run of pictures for the three clouds, the Husk Squad and the Carrier (cloud_look.py). SP_DRY=1: without the graphics card. SP_SHOTS=a,b SP_TAG=c1
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; W=$R/Saved/PurpleFaction/units/clouds/look; mkdir -p $W
KIND=gpu; EXTRA=""; LOG=$W/look_${SP_TAG:-u1}.log
if [ -n "$SP_DRY" ]; then KIND=ue; EXTRA="-nullrhi"; LOG=$W/look_dry.log; fi
rm -f $LOG
E:/Python11/python.exe $R/Source/Tools/ParisMap/run_locked.py $KIND pd-clouds --wait 900 --debuggame -- E:/Python11/python.exe $R/Source/Tools/PurpleDeathUnits/clouds/gate.py 2400 \
  D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe $R/RTS_Survival.uproject \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" \
  "-ExecCmds=r.ProfileGPU.ShowUI 0,py $R/Source/Tools/PurpleDeathUnits/clouds/cloud_look.py" -unattended -nosplash -nosound -NoLiveCoding $EXTRA \
  -DisablePlugins=Fab,BpGeneratorUltimate -ResX=1600 -ResY=900 -abslog=$LOG | grep -v "waiting for"
echo "exit=$?"
grep -E "SPLOOK|LogPython: Error" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-300 | tail -60
echo "own materials that fail: $(grep -aE 'Failed to compile|Default Material will be used' "$LOG" | grep -cE 'M_PD_Cloud|_PD_PurpleSwarm|_PD_RustSwarm|_PD_SporeFog')"
