#!/bin/sh
# sh test.sh logic|map|look|city [seconds]   Tests in a throwaway editor on RTS_ToCopySmall, never saved.
# WAR_LCT_BLIND=1 test.sh city: every step without the graphics card and without pictures.  DEV=1: Development editor.
# logic: no graphics card (ue slot). look: pictures and frame time (gpu slot). -deterministicaudio keeps the speakers silent.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; LOG=$R/Saved/Warsaw/livingcity/logs/test_$1${TAG}.log
EXE=UnrealEditor-Win64-DebugGame.exe; CFG=--debuggame; [ -n "$DEV" ] && { EXE=UnrealEditor.exe; CFG=""; }
if [ -z "$WAR_LCT_BLIND" ] && { [ "$1" = look ] || [ "$1" = city ]; }; then SLOT=gpu; EXTRA="-ResX=1600 -ResY=900"; else SLOT=ue; EXTRA=-nullrhi; fi
rm -f "$LOG"
python $R/Source/Tools/WarsawMap/run_locked.py $SLOT living-city --wait ${WAIT:-90} $CFG -- python -c "import subprocess,sys
p=subprocess.Popen(sys.argv[2:])
try: sys.exit(p.wait(float(sys.argv[1])))
except subprocess.TimeoutExpired:
    p.kill(); sys.exit(124)" ${2:-1150} \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" $R/RTS_Survival.uproject \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" \
  "-ExecCmds=py $R/Source/Tools/WarsawMap/livingcity/test_$1.py" -unattended -nosplash -NoLiveCoding -deterministicaudio $EXTRA \
  -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > ${LOG%.log}.lock.txt 2>&1
echo "exit=$?"
grep -E "WARLCT|LogPython: Error|Failed to compile Material|WAR_LCT.*(Error|error)|Script Msg.*LCT" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-1800 | tail -90
