#!/bin/bash
# Glass materials of the Purple Death test, headless, no graphics card: bash glass_mats.sh [masters] [instances] [verify] [compile]      (no word = all four)
# instances alone: after the models are imported again (head size, textures of the patch). Logs: Saved/PurpleFaction/glass_test/materials
R=D:/UE5Projects/RTS_Survival; OUT=$R/Saved/PurpleFaction/glass_test/materials; HERE=$R/Source/Tools/PurpleDeathGrowth/glass
[ $# = 0 ] && set -- masters instances verify compile
if [ -z "$PDG_INSIDE" ]; then
  export PDG_INSIDE=1
  exec E:/Python11/python.exe $R/Source/Tools/ParisMap/run_locked.py ue pd-glass-mats --wait 60 --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" $HERE/glass_mats.sh "$@"
fi
export PATH=/usr/bin:/mingw64/bin:$PATH MSYS_NO_PATHCONV=1
UE=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe
QUIET="-unattended -nosplash -nullrhi -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate"
for step in "$@"; do
  status=$(powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r'); echo "== $step, owner: $status, $(date +%H:%M:%S)"
  LOG=$OUT/$step.log
  if [ $step = compile ]; then
    # as spines/sp_compile.sh: fills the shader cache for the game (SM6); a bad material is reported only here
    INI=""; SECTIONS=""; n=0
    for f in $R/Content/RTS_Survival/Environment/PurpleDeathGrowth/Tests/Glass/M*_PDG_*.uasset; do
      case $f in */M_PDG_SpecimenGlass.*|*/M_PDG_VolcanicGlass.*|*/M_PDG_BombGlass.*|*/MI_PDG_CrawlerHead.*|*/MI_PDG_RamPlate.*|*/MI_PDG_Growth.*) ;; *) continue;; esac
      n=$((n+1)); INI="$INI${INI:+,}[PDCheck$n]:Map=$f"; SECTIONS="$SECTIONS${SECTIONS:++}PDCheck$n"
    done
    rm -f $LOG
    $UE $R/RTS_Survival.uproject -run=DerivedDataCache -fill -TargetPlatform=Windows -MAPINISECTION=$SECTIONS "-ini:Editor:$INI" "-LogCmds=LogMaterial Verbose" $QUIET -abslog=$LOG > /dev/null 2>&1
    E="Failed to compile|Default Material will be used in game|Missing function input|Missing function output|error X[0-9]"
    grep -aE "$E" $LOG | cut -c1-400 | sort -u | head -20
    ASKED=$(grep -aoE "[0-9]+ packages to load from command line" $LOG | cut -d' ' -f1); BAD=$(grep -acE "$E" $LOG)
    # proof that each one really went through the compiler for SM6, or came out of the cache of an earlier good compile
    SEEN=0
    for m in SpecimenGlass VolcanicGlass BombGlass; do
      if grep -aqE "Missing cached shadermap for M_PDG_$m in PCD3D_SM6" $LOG; then echo "compile: M_PDG_$m compiled for SM6"; SEEN=$((SEEN+1))
      elif grep -aqE "Loaded shaders for M_PDG_$m from DDC" $LOG; then echo "compile: M_PDG_$m already compiled, from the cache"; SEEN=$((SEEN+1)); fi
    done
    if [ "$n" != 6 ] || [ "$ASKED" != 6 ] || [ $SEEN != 3 ] || ! grep -aq "BeginCacheTime=" $LOG; then echo "compile: NO RESULT ($n files, asked '$ASKED'), see $LOG"; exit 1; fi
    echo "compile: 6 materials asked, errors=$BAD"; [ "$BAD" = 0 ] && echo COMPILE_OK || { echo COMPILE_BAD; exit 1; }
    continue
  fi
  if [ "$status" = HANDS_OFF ] && [ $step != verify ]; then echo "HANDS_OFF: nothing changed"; exit 1; fi
  SCRIPT=build_glass.py; [ $step = verify ] && SCRIPT=verify_glass.py
  for attempt in 1 2 3; do                         # this editor crashes at startup now and then
    rm -f $LOG
    PDG_STEP=$step $UE $R/RTS_Survival.uproject -run=pythonscript -script="$HERE/$SCRIPT" $QUIET -abslog=$LOG > /dev/null 2>&1
    grep -aqE "PDG_DONE|Traceback" $LOG && break
    echo "attempt $attempt gave no result"
  done
  grep -aE "PDG|LogPython: Error|Traceback|Failed to compile" $LOG | sed 's/^.*LogPython: //' | cut -c1-1800
  grep -aq "PDG_DONE step=$step errors=0" $LOG || exit 1
done
