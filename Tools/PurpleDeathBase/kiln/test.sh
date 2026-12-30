#!/bin/bash
# Glass Kiln tests on the DebugGame build without the graphics card: bash test.sh [filter]    Log: Saved/PurpleFaction/base/kiln/test_<filter>.log
R=D:/UE5Projects/RTS_Survival; F=${1:-RTS.PurpleDeath.GlassKiln}; LOG=$R/Saved/PurpleFaction/base/kiln/test_$F.log
if [ -z "$PDKILN_INSIDE" ]; then
  export PDKILN_INSIDE=1
  exec E:/Python11/python.exe $R/Source/Tools/ParisMap/run_locked.py ue pd-kiln --wait 90 --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" $R/Source/Tools/PurpleDeathBase/kiln/test.sh "$F"
fi
export PATH=/usr/bin:/mingw64/bin:$PATH MSYS_NO_PATHCONV=1; rm -f $LOG
timeout 900 D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe $R/RTS_Survival.uproject "-ExecCmds=Automation RunTests $F; Quit" -unattended -nosplash -nullrhi -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
grep -aE "Found [0-9]+ automation|Test Completed|LogAutomationController: Error|Fatal error|Assertion failed" $LOG | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-300
echo "passed $(grep -acE 'Test Completed. Result=.Success' $LOG), failed $(grep -acE 'Test Completed. Result=.Fail' $LOG)"
