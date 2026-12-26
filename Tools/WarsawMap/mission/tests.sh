#!/bin/bash
# usage: tests.sh <tag> <filter+filter>. Headless automation run in one ue slot; prints result counts and failures.
cd /d/UE5Projects/RTS_Survival
R=D:/UE5Projects/RTS_Survival/Saved/Warsaw/mission/logs
rm -rf $R/report_$1
python Source/Tools/WarsawMap/mission/wait_mem.py 14
python Source/Tools/WarsawMap/run_locked.py ue warsaw-mission --wait 90 -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -unattended -nullrhi -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate "-ExecCmds=Automation RunTests $2" "-TestExit=Automation Test Queue Empty" -ReportExportPath=$R/report_$1 -abslog=$R/tests_$1.log > $R/tests_$1.out 2>&1
echo "exit $?"
python Source/Tools/WarsawMap/mission/read_tests.py "$R/report_$1/index.json"
