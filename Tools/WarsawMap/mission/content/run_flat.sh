#!/bin/bash
# usage: run_flat.sh <checkpoint|none> <seconds> [command ...]
# Plays the flat map headless, runs the commands ("Warsaw" console words, also "Wait 20"), plays on for so many seconds and quits.
# Prints the RTS_WARSAW lines and errors. SEED=2 picks other dice, NAME=x another log name, DRY=1 only shows the call.
# Example: run_flat.sh Crossing 60 "State" "Wait 30" "State"
source D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/mission/content/unreal_run.sh
[ $# -ge 2 ] || { sed -n 2,5p "$0"; exit 1; }
START=$1; SECONDS_TO_PLAY=$2; shift 2
MAP=$(python -c "import json;print(json.load(open('$C/map.json'))['flat']['map'])")
SCRIPT=""; for COMMAND in "$@"; do SCRIPT+="$COMMAND;"; done
SCRIPT+="Wait $SECONDS_TO_PLAY;State;Quit"
PICK=(); [ "$START" = none ] || PICK=("-WarsawStart=$START")
LOG=$R/Saved/Warsaw/mission/runs/${NAME:-$START}.log
# Loading and the wait of the script for the mission take up to seven minutes; limit.py then ends only its own game.
LIMIT=$((SECONDS_TO_PLAY + 420)); for COMMAND in "$@"; do case "$COMMAND" in Wait\ *) LIMIT=$((LIMIT + ${COMMAND#Wait }));; esac; done
CALL=(python $W/run_locked.py ue warsaw-mission --wait 60 -- python $W/mission/limit.py $LIMIT "$BIN/UnrealEditor-Cmd.exe" $R/RTS_Survival.uproject
      $MAP -game "${OPTIONS[@]}" "${PICK[@]}" -WarsawSeed=${SEED:-1} "-WarsawScript=$SCRIPT" "-abslog=$LOG")
[ -n "$DRY" ] && { printf '%s\n' "${CALL[@]}"; exit 0; }
rm -f $LOG
python $W/mission/wait_mem.py 14
"${CALL[@]}" > "${LOG%.log}.out" 2>&1
CODE=$?
grep -a "RTS_WARSAW\|Fatal error\|Assertion failed\|Ensure condition\|LogOutputDevice: Error\|Blueprint Runtime Error" $LOG | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-500
case $CODE in 0) ;; 75) echo "no free slot, try again";; 124) echo "ended after $LIMIT s";; *) echo "exit $CODE, log $LOG";; esac
exit $CODE
