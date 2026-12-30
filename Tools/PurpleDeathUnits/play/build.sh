#!/bin/sh
# DebugGame editor build, one at a time. Result in Saved/PurpleFaction/units/play/state and build_ue.log
unset GIT_INDEX_FILE GIT_DIR GIT_WORK_TREE
B=D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/play
/e/Python11/python.exe D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/run_locked.py build pd-units-play --wait 300 --debuggame -- "C:/Program Files/Git/usr/bin/sh.exe" -l D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathUnits/play/build_inner.sh > $B/build_lock.log 2>&1
CODE=$?
grep -E "error [A-Z]*[0-9]+|: error|fatal error|LNK[0-9]+" $B/build_ue.log | sort -u | cut -c1-330 | head -40
[ -n "$PDP_EACH" ] && grep -v "^ok" $B/build_each.log | cut -c1-300
tail -2 $B/build_lock.log; echo "exit $CODE"
