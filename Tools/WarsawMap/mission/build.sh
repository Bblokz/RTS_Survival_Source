#!/bin/bash
# build.sh <tag>: Development editor build through the shared lock; prints errors only.
LOG=D:/UE5Projects/RTS_Survival/Saved/Warsaw/mission/logs/build_$1.log
python D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/run_locked.py build warsaw-mission --wait 120 -- python D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/mission/link_build.py "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Build/BatchFiles/Build.bat" RTS_SurvivalEditor Win64 Development -Project=D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -WaitMutex -NoHotReloadFromIDE -NoEngineChanges -NoHotReload -Module=RTS_Survival $EXTRA > "$LOG" 2>&1
echo "exit $?"
grep -E "error C|error:|fatal error|LNK[0-9]+|NoEngineChanges|Result:|Total execution" "$LOG" | sort -u | head -40
tail -3 "$LOG"
