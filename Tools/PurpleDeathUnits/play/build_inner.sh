#!/bin/sh
# Runs while the build lock is ours: puts the Play files in Source, patches the shared files and builds. When it does not
# compile it keeps the lock and waits up to 8 minutes for fixed files and an empty file "go"; then it puts all back.
# Shared headers make this almost a full build, so taking them out after each mistake would cost everybody more.
R=/d/UE5Projects/RTS_Survival; B=$R/Saved/PurpleFaction/units/play; S=$R/Source/RTS_Survival; P=$S/Units/PurpleDeath/Play
LOG=$B/build_ue.log; export MSYS_NO_PATHCONV=1
rm -f $B/go $B/state; PY=/e/Python11/python.exe
rm -rf $B/before; mkdir -p $B/before/Play
[ -d $P ] && cp -r $P/. $B/before/Play/
$PY D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathUnits/play/apply_shared.py --backup || { echo "shared files changed: nothing built"; exit 2; }
for round in 1 2 3 4 5 6; do
  mkdir -p $P/Tests
  for f in $B/src/*.h $B/src/*.cpp; do cmp -s $f $P/$(basename $f) || cp $f $P/; done
  for f in $B/src/Tests/*; do cmp -s $f $P/Tests/$(basename $f) || cp $f $P/Tests/; done
  echo "building $round" > $B/state
  cmd /c "D:\\UnrealEngine\\UE5.5_ReleaseBranch\\UnrealEngine\\Engine\\Build\\BatchFiles\\Build.bat" RTS_SurvivalEditor Win64 DebugGame "-Project=D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" -WaitMutex -NoHotReload -NoEngineChanges -Module=RTS_Survival > $LOG 2>&1
  CODE=$?
  [ $CODE -eq 0 ] && { echo "built $round" > $B/state; exit 0; }
  echo "failed $round" > $B/state
  if ! grep -E "error [A-Z]+[0-9]+" $LOG | grep -qE "PurpleDeath.Play|LNK"; then
    echo "failed $round, only in files of others: lock released, ours stay in" > $B/state
    exit 3
  fi
  for i in $(seq 96); do [ -f $B/go ] && break; sleep 5; done
  [ -f $B/go ] || break
  rm -f $B/go
done
$PY D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathUnits/play/apply_shared.py --restore
rm -f $P/PD*.h $P/PD*.cpp $P/WeaponStateSting.* $P/Tests/PD*; cp -r $B/before/Play/. $P/
echo "put back" > $B/state
exit 1
