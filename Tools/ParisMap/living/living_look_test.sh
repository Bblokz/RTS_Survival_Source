#!/bin/sh
# Runs living_look_test.py in a throwaway editor on RTS_ToCopySmall (never saved), holding the Paris gpu slot.
# usage: living_look_test.sh [timeout_s]     -deterministicaudio keeps it silent on the speakers
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
LOG=$R/Saved/Paris/living/logs/look.log
rm -f "$LOG"
python $R/Source/Tools/ParisMap/run_locked.py gpu paris-living --debuggame -- python -c "import subprocess,sys
p=subprocess.Popen(sys.argv[2:])
try: sys.exit(p.wait(float(sys.argv[1])))
except subprocess.TimeoutExpired:
    p.kill(); sys.exit(124)" ${1:-900} \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe" $R/RTS_Survival.uproject \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" \
  "-ExecCmds=py $R/Source/Tools/ParisMap/living/living_look_test.py" -unattended -nosplash -NoLiveCoding -deterministicaudio \
  -DisablePlugins=Fab,BpGeneratorUltimate -ResX=1600 -ResY=900 -abslog=$LOG
echo "exit=$?"
grep -E "PARLIV|LogPython: Error|Failed to compile Material|BP_PAR_LIV.*(Error|error)" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | tail -60
