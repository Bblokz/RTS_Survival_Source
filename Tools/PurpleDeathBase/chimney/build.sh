#!/bin/sh
# DebugGame editor build under the shared build lock. Log: Saved/PurpleFaction/base/chimney/build_ue.log
unset GIT_INDEX_FILE GIT_DIR GIT_WORK_TREE
R=D:/UE5Projects/RTS_Survival; O=$R/Saved/PurpleFaction/base/chimney
if [ -z "$PDC_INSIDE" ]; then
  export PDC_INSIDE=1
  /e/Python11/python.exe $R/Source/Tools/ParisMap/run_locked.py build pd-chimney --wait 300 --debuggame -- "C:/Program Files/Git/usr/bin/sh.exe" -l $R/Source/Tools/PurpleDeathBase/chimney/build.sh > $O/build_lock.log 2>&1
  CODE=$?
  grep -E "error [A-Z]*[0-9]+|: error|fatal error|LNK[0-9]+" $O/build_ue.log | sort -u | cut -c1-330 | head -40
  tail -3 $O/build_ue.log; tail -2 $O/build_lock.log; echo "exit $CODE"; exit $CODE
fi
export MSYS_NO_PATHCONV=1
DLL=/d/UE5Projects/RTS_Survival/Binaries/Win64/UnrealEditor-RTS_Survival-Win64-DebugGame.dll
KEEP=/d/UE5Projects/RTS_Survival/Saved/PurpleFaction/base/chimney/last_good.dll
cp -p "$DLL" "$KEEP"
cmd /c "D:\\UnrealEngine\\UE5.5_ReleaseBranch\\UnrealEngine\\Engine\\Build\\BatchFiles\\Build.bat" RTS_SurvivalEditor Win64 DebugGame "-Project=D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" -WaitMutex -NoHotReload -NoEngineChanges -Module=RTS_Survival > $O/build_ue.log 2>&1
CODE=$?
[ -f "$DLL" ] || cp -p "$KEEP" "$DLL"                # a failed link leaves no DLL, and everybody else needs one
rm -f "$KEEP"; exit $CODE
