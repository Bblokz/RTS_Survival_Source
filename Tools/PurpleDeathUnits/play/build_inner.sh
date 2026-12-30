#!/bin/sh
# Runs while the build lock is ours. The files of the units are in Source/RTS_Survival/Units/PurpleDeath/Play.
# PDP_BEFORE: a Python step that changes our sources, run while the build lock is ours so nobody compiles half of it.
if [ -n "$PDP_BEFORE" ]; then /e/Python11/python.exe "$PDP_BEFORE" || exit 9; fi
B=/d/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/play; export MSYS_NO_PATHCONV=1; mkdir -p $B
echo "building" > $B/state
DLL=/d/UE5Projects/RTS_Survival/Binaries/Win64/UnrealEditor-RTS_Survival-Win64-DebugGame.dll
cp -p "$DLL" $B/last_good.dll
compile() { cmd /c "D:\\UnrealEngine\\UE5.5_ReleaseBranch\\UnrealEngine\\Engine\\Build\\BatchFiles\\Build.bat" RTS_SurvivalEditor Win64 DebugGame "-Project=D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" -WaitMutex -NoHotReload -NoEngineChanges -Module=RTS_Survival > $B/build_ue.log 2>&1; }
# UBT can miss a .cpp that was put there a moment ago; the link then fails on it and the second try finds it.
compile || { grep -q "LNK2019" $B/build_ue.log && ! grep -q "error C[0-9]" $B/build_ue.log && compile; } \
  && { rm -f $B/last_good.dll; echo "built" > $B/state
       if [ -n "$PDP_EACH" ]; then /e/Python11/python.exe D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathUnits/play/each.py > $B/build_each.log 2>&1; fi
       exit 0; }
# A failed link leaves no DLL, and the runs of everybody else need one.
[ -f "$DLL" ] || cp -p $B/last_good.dll "$DLL"
rm -f $B/last_good.dll
echo "failed" > $B/state; exit 1
