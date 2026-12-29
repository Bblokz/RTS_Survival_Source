# Sourced by the scripts of this folder: paths, the slot queue and the editor options every run needs.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
W=$R/Source/Tools/VelbertMap
C=$W/mission/content
BIN=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64
# DBG=1: the DebugGame editor.
EDITOR=$BIN/UnrealEditor${DBG:+-Win64-DebugGame}.exe
EDITOR_CMD=$BIN/UnrealEditor${DBG:+-Win64-DebugGame}-Cmd.exe
OPTIONS=(-unattended -nullrhi -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate)
# EXTRA_OPTIONS: more words for the command line, without spaces inside a word.
OPTIONS+=($EXTRA_OPTIONS)
mkdir -p V:/RR_Velbert/mission/logs V:/RR_Velbert/mission/runs

# may_change_assets: the toolbar button of the owner keeps every agent out.
may_change_assets() {
  local status; status=$(powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1)
  echo "$status" | head -3
  case "$(echo "$status" | head -1)" in *HANDS_OFF*) echo "the owner keeps agents out, nothing done"; return 1;; esac
}

# commandlet <log name> <python file>: one slot, prints the VELBERT_CONTENT lines. Fails unless the script reported "ok".
commandlet() {
  local log=V:/RR_Velbert/mission/logs/$1.log
  python $W/mission/wait_mem.py 14
  local slot=(python $W/run_locked.py ue vel-mission --wait 180 ${DBG:+--debuggame} --)
  [ -n "$VELBERT_IN_SLOT" ] && slot=()
  "${slot[@]}" "$EDITOR_CMD" $R/RTS_Survival.uproject \
    -run=pythonscript "-script=$2" "${OPTIONS[@]}" "-abslog=$log" > "${log%.log}.out" 2>&1
  local code=$?
  [ $code = 75 ] && { echo "no free slot, try again"; return 75; }
  echo "editor exit $code, log $log"
  grep -a "VELBERT_CONTENT\|Fatal error\|Assertion failed" $log | sed 's/^.*VELBERT_CONTENT/VELBERT_CONTENT/' | cut -c1-600
  grep -aq "VELBERT_CONTENT .* FAILED" $log && return 1
  grep -aq "VELBERT_CONTENT .* ok, 0 problems" $log
}
