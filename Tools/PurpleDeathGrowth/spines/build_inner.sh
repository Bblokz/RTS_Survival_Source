#!/bin/sh
# Runs inside the build lock (build.sh calls it): puts a change into Source, builds, and takes the change out again when the build fails.
# usage: build_inner.sh [patch.py]   PATCH_FILES = the files it changes, relative to RTS_Survival/Environment/PurpleDeathGrowth
R=D:/UE5Projects/RTS_Survival; S=$R/Source/RTS_Survival/Environment/PurpleDeathGrowth; LOG=$R/Saved/PurpleFaction/units/spines/build.log
KEEP=$R/Saved/PurpleFaction/units/spines/undo; UBT=$R/Saved/PurpleFaction/units/spines/build_ue.log
build() {
  cmd /c "D:\\UnrealEngine\\UE5.5_ReleaseBranch\\UnrealEngine\\Engine\\Build\\BatchFiles\\Build.bat" RTS_SurvivalEditor Win64 DebugGame "-Project=D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" -WaitMutex -NoHotReload -Module=RTS_Survival -NoEngineChanges > $1 2>&1
}
export MSYS_NO_PATHCONV=1
# A list beside the patch wins: it can still be changed while the build waits for its turn.
[ -n "$1" ] && [ -f "$1.files" ] && PATCH_FILES=$(cat "$1.files")
if [ -n "$1" ]; then
  mkdir -p $KEEP
  for f in $PATCH_FILES; do cp -p $S/$f $KEEP/$(echo $f | tr / _) || exit 9; done
  python "$1" || { echo "PATCH REFUSED"; exit 8; }
fi
build $UBT; CODE=$?
[ $CODE = 0 ] && { echo "BUILT"; exit 0; }
if [ -n "$1" ]; then
  # Without a new date the build would not see that they are back.
  for f in $PATCH_FILES; do cp $KEEP/$(echo $f | tr / _) $S/$f; done
  echo "FAILED, change taken out"; build $UBT.undo; echo "build without it: $?"
fi
exit $CODE
