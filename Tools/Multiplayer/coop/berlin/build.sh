#!/bin/bash
# Builds the Development editor; prints the distinct errors. usage: build.sh <tag>
cd /d/UE5Projects/RTS_Survival
L=Saved/SinglePlayerBaseline/berlin_$1.log
cmd //c "D:\\UnrealEngine\\UE5.5_ReleaseBranch\\UnrealEngine\\Engine\\Build\\BatchFiles\\Build.bat RTS_SurvivalEditor Win64 Development -Project=D:\\UE5Projects\\RTS_Survival\\RTS_Survival.uproject -WaitMutex -NoHotReloadFromIDE" > $L 2>&1
echo "build exit $?"; grep -E ' error |: error|LNK' $L | sort -u | cut -c1-260 | head -40
