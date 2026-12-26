#!/bin/sh
# Tests in a throwaway editor on RTS_ToCopySmall (never saved). usage: lrv_test.sh logic|look [timeout_s]
# logic: no graphics card (ue slot). look: pictures and frame time (gpu slot). -deterministicaudio keeps the speakers silent.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
LOG=$R/Saved/Warsaw/living_river/logs/$1.log
TEST=$1; [ "$1" = rehearse ] && { TEST=look; export LRV_DRY=1; }        # rehearse: look without pictures, on a ue slot
if [ "$1" = look ]; then SLOT=gpu; EXTRA="-ResX=1600 -ResY=900"; else SLOT=ue; EXTRA=-nullrhi; fi
rm -f "$LOG"
python $R/Source/Tools/WarsawMap/run_locked.py $SLOT living-river --debuggame -- python -c "import subprocess,sys
p=subprocess.Popen(sys.argv[2:])
try: sys.exit(p.wait(float(sys.argv[1])))
except subprocess.TimeoutExpired:
    p.kill(); sys.exit(124)" ${2:-1100} \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe" $R/RTS_Survival.uproject \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" \
  "-ExecCmds=py $R/Source/Tools/WarsawMap/living_river/lrv_${TEST}_test.py" -unattended -nosplash -NoLiveCoding -deterministicaudio $EXTRA \
  -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit=$?"
grep -E "WARLRV|LogPython: Error|Failed to compile Material|BP_WAR_LRV.*(Error|error)|Script Msg.*LRV" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-1500 | tail -90
