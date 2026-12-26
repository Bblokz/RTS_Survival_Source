#!/bin/bash
# check.sh <file.cpp> [more.cpp]: compiles single files without linking, so it needs no slot. Paths from Source/RTS_Survival.
# Gives way to a waiting shared build first: Unreal allows one compile per engine.
python D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/shared_build.py yield 25
A=()
for F in "$@"; do [ -f "D:/UE5Projects/RTS_Survival/Source/RTS_Survival/$F" ] || { echo "no file $F"; exit 2; }; A+=("-SingleFile=D:/UE5Projects/RTS_Survival/Source/RTS_Survival/$F"); done
L=D:/UE5Projects/RTS_Survival/Saved/Warsaw/mission/logs/check_$$.log
D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Build/BatchFiles/Build.bat RTS_SurvivalEditor Win64 Development -Project=D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -WaitMutex -NoHotReloadFromIDE "${A[@]}" > $L 2>&1
echo "exit $?"
grep -E "error|\[[0-9]+/" $L | sort -u | head -40; grep "Total execution" $L
