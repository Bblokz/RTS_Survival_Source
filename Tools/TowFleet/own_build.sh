#!/bin/bash
# own_build.sh : builds in V:/RR_TowBuild, a copy of the source with a junction to the real Content, so that half finished work
# of other sessions cannot break this build and nobody holds its DLL. Only the towing files are copied over first.
# Remove the junction V:/RR_TowBuild/Content (rmdir) before you ever delete that folder.
M=/d/UE5Projects/RTS_Survival/Source/RTS_Survival/Units/TeamWeapons; T=/v/RR_TowBuild; LOG=$T/build.log
cp -ru $M/TowPhysics $T/Source/RTS_Survival/Units/TeamWeapons/
cp -u $M/Tests/TeamWeaponQualityTestSubsystem.* $T/Source/RTS_Survival/Units/TeamWeapons/Tests/
export MSYS2_ARG_CONV_EXCL='*'; unset GIT_INDEX_FILE; cd /d
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Build/BatchFiles/Build.bat" RTS_SurvivalEditor Win64 DebugGame \
  -Project=V:/RR_TowBuild/RTS_Survival.uproject -WaitMutex -NoHotReload -NoHotReloadFromIDE -NoEngineChanges -Module=RTS_Survival > $LOG 2>&1
R=$?; echo "build exit $R"; grep -E "error C|error :|: error|LNK[12]|Total execution" $LOG | sort -u | cut -c1-300 | head -30
exit $R
