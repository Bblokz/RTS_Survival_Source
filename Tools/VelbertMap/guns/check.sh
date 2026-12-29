#!/bin/bash
# check.sh: compiles the C++ files of this package alone, without linking, before they go to the shared build. Gives way to a waiting shared build.
R=D:/UE5Projects/RTS_Survival; L=V:/RR_Velbert/guns/logs/check.log
python $R/Source/Tools/WarsawMap/shared_build.py yield 40
A=(); for F in "$R"/Source/RTS_Survival/Environment/Velbert/Guns/*.cpp; do A+=("-SingleFile=$F"); done
D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Build/BatchFiles/Build.bat RTS_SurvivalEditor Win64 DebugGame -Project=$R/RTS_Survival.uproject -WaitMutex -NoHotReloadFromIDE -NoEngineChanges "${A[@]}" > $L 2>&1
echo "exit $?"
grep -E "error|\[[0-9]+/" $L | sort -u | cut -c1-300 | head -40
