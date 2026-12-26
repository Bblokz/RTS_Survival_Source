#!/bin/bash
# check_ship.sh [file.cpp...]   Compiles single files the way the finished game does (Shipping, no editor), without linking. Without files:
# every .cpp of the mission and of the tactical map. The editor hides missing includes that this finds (WarsawStartSubsystem.cpp, 2026-12-25).
python D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/shared_build.py yield 25
R=D:/UE5Projects/RTS_Survival/Source/RTS_Survival
[ $# = 0 ] && set -- $(cd $R && find Missions/Warsaw GameUI/MiniMap/FullMapView -name "*.cpp" | sort)
A=(); for F in "$@"; do [ -f "$R/$F" ] || { echo "no file $F"; exit 2; }; A+=("-SingleFile=$R/$F"); done
L=D:/UE5Projects/RTS_Survival/Saved/Warsaw/mission/logs/check_ship_$$.log
D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Build/BatchFiles/Build.bat RTS_Survival Win64 Shipping -Project=D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -WaitMutex -NoHotReloadFromIDE -NoEngineChanges "${A[@]}" > $L 2>&1
echo "exit $?, $# files"
grep -E "error|\[[0-9]+/" $L | sort -u | grep -E "error|\[($#|1)/" | head -40; grep "Total execution" $L
