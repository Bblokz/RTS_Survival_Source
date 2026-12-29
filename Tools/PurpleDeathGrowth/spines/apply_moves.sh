#!/bin/bash
# The new movements of the spines into the assets, headless: bash apply_moves.sh [apply] [verify] [compile]      (no word = all three). Run moves.py before.
R=D:/UE5Projects/RTS_Survival; OUT=$R/Saved/PurpleFaction/units/spines; HERE=$R/Source/Tools/PurpleDeathGrowth/spines
[ $# = 0 ] && set -- apply verify compile
if [ -z "$SPM_INSIDE" ]; then
  export SPM_INSIDE=1
  exec E:/Python11/python.exe $R/Source/Tools/ParisMap/run_locked.py ue pd-spines --wait 300 --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" $HERE/apply_moves.sh "$@"
fi
export PATH=/usr/bin:/mingw64/bin:$PATH MSYS_NO_PATHCONV=1
UE=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe
QUIET="-unattended -nosplash -nullrhi -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate"
run() {   # script
  LOG=$OUT/$(basename $1 .py).log
  for attempt in 1 2 3; do                         # this editor crashes at startup now and then
    rm -f $LOG
    $UE $R/RTS_Survival.uproject -run=pythonscript -script="$1" $QUIET -abslog=$LOG > /dev/null 2>&1
    grep -aqE "SPM_DONE|SP_DONE|Traceback" $LOG && break
    echo "attempt $attempt gave no result"
  done
  grep -aE "SPM|SP |SP_|LogPython: Error|Traceback" $LOG | sed 's/^.*LogPython: //' | cut -c1-400
}
for step in "$@"; do
  status=$(powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r'); echo "== $step, owner: $status, $(date +%H:%M:%S)"
  case $step in
    apply)
      case $status in HANDS_OFF|PLAYTESTING) echo "$status: nothing changed"; exit 1;; esac
      G=$R/Content/RTS_Survival/Environment/PurpleDeathGrowth
      if [ ! -d $OUT/before ]; then
        mkdir -p $OUT/before
        cp $G/Materials/Functions/MF_PD_SpinePose.uasset $OUT/before/
        for n in Lancet_A Lancet_B Lancet_C Tusk Scythe Quill; do cp $G/Materials/Organisms/Textures/T_PD_${n}_Pose.uasset $G/Materials/Organisms/MI_PD_$n.uasset $G/Meshes/SM_PD_$n.uasset $OUT/before/; done
      fi
      run $HERE/apply_moves.py; grep -aq "SPM_DONE fails=0" $LOG || exit 1;;
    verify)
      run $HERE/check_function.py; grep -aq "SPM_DONE fails=0" $LOG || exit 1
      run $R/Source/Tools/ParisMap/spines/sp_wiring.py; grep -aq "SP_DONE bad=0" $LOG || exit 1;;
    compile) EXE=UnrealEditor-Win64-DebugGame bash $R/Source/Tools/ParisMap/spines/sp_compile.sh users;;
  esac
done
