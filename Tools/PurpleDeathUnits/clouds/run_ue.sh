#!/bin/bash
# Builds the clouds in Unreal without the graphics card: bash run_ue.sh masters instances,meshes compile      (each word a process of its own). Logs: Saved/PurpleFaction/units/clouds
R=D:/UE5Projects/RTS_Survival; HERE=$R/Source/Tools/PurpleDeathUnits/clouds; W=$R/Saved/PurpleFaction/units/clouds
if [ -z "$PDC_INSIDE" ]; then
  export PDC_INSIDE=1
  exec E:/Python11/python.exe $R/Source/Tools/ParisMap/run_locked.py ue pd-unit-models --wait 60 --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" $HERE/run_ue.sh "$@"
fi
export PATH=/usr/bin:/mingw64/bin:$PATH MSYS_NO_PATHCONV=1
UE=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe
QUIET="-unattended -nosplash -nullrhi -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate"
U=/Game/RTS_Survival/Units/PurpleDeath
NAMES="Shared/M_PD_CloudGlass Shared/M_PD_CloudRust Shared/M_PD_CloudFog PurpleSwarm/MI_PD_PurpleSwarm_Body RustSwarm/MI_PD_RustSwarm_Body SporeFog/MI_PD_SporeFog_Body SporeFog/MI_PD_SporeFog_Fog"
for step in "$@"; do
  status=$(powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r'); echo "== $step, owner: $status, $(date +%H:%M:%S)"
  if [ "$status" = HANDS_OFF ]; then echo "HANDS_OFF: nothing changed"; exit 1; fi
  LOG=$W/ue_${step//,/_}.log
  if [ $step = compile ]; then
    INI=""; SECTIONS=""; n=0; PATHS=""; rm -f $LOG
    for f in $NAMES; do n=$((n+1)); INI="$INI${INI:+,}[PDCloud$n]:Map=$R/Content/RTS_Survival/Units/PurpleDeath/$f.uasset"; SECTIONS="$SECTIONS${SECTIONS:++}PDCloud$n"; PATHS="$PATHS $U/$f"; done
    while read -r mod rest; do
      $UE $R/RTS_Survival.uproject -run=DerivedDataCache -fill -TargetPlatform=Windows -SubsetMod=$mod -SubsetTarget=$rest -MAPINISECTION=$SECTIONS "-ini:Editor:$INI" "-LogCmds=LogMaterial Verbose" $QUIET -abslog=$W/part.log > /dev/null 2>&1 < /dev/null
      cat $W/part.log >> $LOG; rm -f $W/part.log
    done < <(E:/Python11/python.exe $R/Source/Tools/PurpleDeathUnits/models/subset.py $PATHS | tr -d '\r')
    X="Failed to compile|Default Material will be used in game|Missing function input|Missing function output|error X[0-9]|\.ush.*error|error:"
    grep -aE "$X" $LOG | cut -c1-600 | sort -u | head -20; BAD=$(grep -acE "$X" $LOG); SEEN=0
    for f in $NAMES; do m=$(basename $f); if grep -aqE "Loading \([0-9]+\) .*/$m\.uasset" $LOG; then SEEN=$((SEEN+1)); else echo "compile: $m NOT LOADED"; fi; done
    for m in M_PD_CloudGlass M_PD_CloudRust M_PD_CloudFog; do
      k=$(grep -aoE "(Loaded shaders for|Saved shaders for) [^ ]*$m .*" $LOG | grep -aoE "key hash: [0-9a-f]+" | sort -u | wc -l); echo "compile: $m shader sets ready: $k"; [ $k -gt 0 ] || BAD=$((BAD+1))
    done
    echo "compile: $n files, loaded $SEEN, errors=$BAD"; [ $BAD = 0 ] && [ $SEEN = $n ] && echo COMPILE_OK || { echo COMPILE_BAD; exit 1; }
    continue
  fi
  for attempt in 1 2 3; do
    rm -f $LOG
    PDC_STEPS=$step $UE $R/RTS_Survival.uproject -run=pythonscript -script="$HERE/import_clouds.py" $QUIET -abslog=$LOG > /dev/null 2>&1
    grep -aqE "PDC_DONE|Traceback" $LOG && break; echo "attempt $attempt gave no result"
  done
  grep -aE "PDC|LogPython: Error|Failed to compile" $LOG | sed 's/^.*LogPython: //' | cut -c1-1500
  grep -aq "PDC_DONE bad=0" $LOG || exit 1
done
