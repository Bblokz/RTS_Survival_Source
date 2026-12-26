#!/bin/bash
# test.sh logic|pics furniture|cover|station [timeout_s]: throwaway editor on RTS_ToCopySmall through the lock tool (map never saved).
# furniture runs in the DebugGame editor; station in the Development editor, whose DLL has AParisMetroStation. DEV=1: always Development.
export MSYS_NO_PATHCONV=1 MSYS2_ARG_CONV_EXCL='*' STREETS_MODE=$1 STREETS_PART=$2
R=D:/UE5Projects/RTS_Survival; L=$R/Saved/Paris/streets/test_$1_$2.log
if [ "$1" = pics ]; then KIND=gpu; G="-RenderOffscreen"; else KIND=ue; G="-nullrhi"; fi
if [ "$2" = station ] || [ -n "$DEV" ]; then X=UnrealEditor.exe; O=""; else X=UnrealEditor-Win64-DebugGame.exe; O="--debuggame"; fi
python $R/Source/Tools/ParisMap/run_locked.py $KIND paris-streets --wait 90 $O -- python $R/Source/Tools/ParisMap/streets/limit.py ${3:-900} \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$X" $R/RTS_Survival.uproject \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" \
  "-ExecCmds=py $R/Source/Tools/ParisMap/streets/streets_test.py" $G -unattended -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$L > /dev/null 2>&1
echo "exit $?"; grep -a "STREETS_TEST" $L | cut -c1-900
