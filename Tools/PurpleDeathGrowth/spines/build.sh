#!/bin/sh
# Builds the DebugGame editor DLL under the shared build lock; prints errors and the result. usage: [PATCH_FILES="a.cpp b.h"] build.sh [patch.py]
R=D:/UE5Projects/RTS_Survival; O=$R/Saved/PurpleFaction/units/spines
unset GIT_INDEX_FILE GIT_DIR GIT_WORK_TREE
export MSYS_NO_PATHCONV=1
python $R/Source/Tools/ParisMap/run_locked.py build pd-spines --wait 300 --debuggame -- "C:/Program Files/Git/usr/bin/sh.exe" -l $R/Source/Tools/PurpleDeathGrowth/spines/build_inner.sh "$@" > $O/build.log 2>&1
CODE=$?
grep -hE "error [A-Z]*[0-9]+|: error|fatal error|LNK[0-9]+" $O/build_ue.log | sort -u | cut -c1-400 | head -40
tail -4 $O/build.log; tail -2 $O/build_ue.log | cut -c1-200
echo "exit $CODE"
exit $CODE
