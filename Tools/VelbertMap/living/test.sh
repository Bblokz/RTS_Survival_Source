#!/bin/bash
# test.sh logic|look|place|states [seconds]   Throwaway DebugGame editor, never saved. logic: RTS_ToCopySmall, no graphics card; look: pictures and frame time (gpu slot); place: place.py on Ger_Velbert, no graphics card.
export MSYS_NO_PATHCONV=1
BEGAN=$(mktemp)      # a log older than this belongs to an earlier run
EXE=UnrealEditor-Win64-DebugGame.exe; CFG=--debuggame; [ "$VEL_DEV" ] && { EXE=UnrealEditor.exe; CFG=; }      # VEL_DEV=1: the Development editor
R=D:/UE5Projects/RTS_Survival; LOG=V:/RR_Velbert/living/logs/test_$1${VEL_DEV:+_dev}.log
if [ "$1" = look ]; then SLOT=gpu; EXTRA="-ResX=1920 -ResY=1080"; else SLOT=ue; EXTRA=-nullrhi; fi
COPY=(); [ "$1" = place -o "$1" = states ] && COPY=("$(cygpath -m "$(command -v bash)")" $R/Source/Tools/VelbertMap/living/oncopy.sh)      # place: on my own copy of the map
python $R/Source/Tools/VelbertMap/run_locked.py $SLOT vel-living $CFG -- "${COPY[@]}" python -c "import subprocess,sys
p=subprocess.Popen(sys.argv[2:])
try: sys.exit(p.wait(float(sys.argv[1])))
except subprocess.TimeoutExpired:
    p.kill(); sys.exit(124)" ${2:-1100} \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" $R/RTS_Survival.uproject \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" \
  "-ExecCmds=py $R/Source/Tools/VelbertMap/living/test_$1.py" -unattended -nosplash -NoLiveCoding -deterministicaudio $EXTRA \
  -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > V:/RR_Velbert/living/logs/test_$1${VEL_DEV:+_dev}.lock.log 2>&1
CODE=$?; echo "exit=$CODE"
[ $LOG -nt $BEGAN ] || { echo "it did not run, no new log"; tail -2 ${LOG%.log}.lock.log; exit $CODE; }
grep -E "VELLIV|LogPython: Error|Failed to compile Material|VEL_LIV.*(Error|error)|Script Msg.*LIV" $LOG | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-1500 | tail -90
