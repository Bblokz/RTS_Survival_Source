#!/bin/bash
# Glass line of the worms, headless, no graphics card: bash vein.sh [master] [instance] [verify] [compile]      (no word = all four). Logs: Saved/PurpleFaction/units/glass_lines/shader
R=D:/UE5Projects/RTS_Survival; OUT=$R/Saved/PurpleFaction/units/glass_lines/shader; HERE=$R/Source/Tools/PurpleDeathGrowth/glass/vein
[ $# = 0 ] && set -- master instance verify compile
if [ -z "$PDV_INSIDE" ]; then
  export PDV_INSIDE=1
  exec E:/Python11/python.exe $R/Source/Tools/ParisMap/run_locked.py ue pd-glass-lines --wait 60 --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" $HERE/vein.sh "$@"
fi
export PATH=/usr/bin:/mingw64/bin:$PATH MSYS_NO_PATHCONV=1
UE=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe
QUIET="-unattended -nosplash -nullrhi -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate"
for step in "$@"; do
  status=$(powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r'); echo "== $step, owner: $status, $(date +%H:%M:%S)"
  LOG=$OUT/$step.log
  if [ $step = compile ]; then
    D=$R/Content/RTS_Survival/Units/PurpleDeath/Shared
    rm -f $LOG
    $UE $R/RTS_Survival.uproject -run=DerivedDataCache -fill -TargetPlatform=Windows -MAPINISECTION=PDV1+PDV2 "-ini:Editor:[PDV1]:Map=$D/M_PD_GlassVein.uasset,[PDV2]:Map=$D/MI_PD_GlassVein.uasset" "-LogCmds=LogMaterial Verbose" $QUIET -abslog=$LOG > /dev/null 2>&1
    E="Failed to compile|Default Material will be used in game|Missing function input|Missing function output|error X[0-9]|M_PD_GlassVein.*(missing|usage)"
    grep -aE "$E" $LOG | cut -c1-400 | sort -u | head -20; BAD=$(grep -acE "$E" $LOG)
    grep -aoE "(Missing cached shadermap for|Loaded shaders for|Saved shaders for) M_PD_GlassVein.{0,60}" $LOG | sort | uniq -c
    grep -aqE "(Missing cached shadermap for|Loaded shaders for) M_PD_GlassVein" $LOG && grep -aq "BeginCacheTime=" $LOG || { echo "compile: NO RESULT, see $LOG"; exit 1; }
    echo "compile: errors=$BAD"; [ "$BAD" = 0 ] && echo COMPILE_OK || { echo COMPILE_BAD; exit 1; }
    continue
  fi
  if [ "$status" = HANDS_OFF ] && [ $step != verify ]; then echo "HANDS_OFF: nothing changed"; exit 1; fi
  SCRIPT=build_vein.py; [ $step = verify ] && SCRIPT=verify_vein.py
  for attempt in 1 2 3; do                         # this editor crashes at startup now and then
    rm -f $LOG
    PDV_STEP=$step $UE $R/RTS_Survival.uproject -run=pythonscript -script="$HERE/$SCRIPT" $QUIET -abslog=$LOG > /dev/null 2>&1
    grep -aqE "PDV_DONE|Traceback" $LOG && break
    echo "attempt $attempt gave no result"
  done
  grep -aE "PDV|LogPython: Error|Traceback|Failed to compile" $LOG | sed 's/^.*LogPython: //' | cut -c1-1800
  grep -aq "PDV_DONE step=$step errors=0" $LOG || exit 1
done
