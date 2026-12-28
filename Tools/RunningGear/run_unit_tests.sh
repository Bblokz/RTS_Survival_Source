#!/bin/bash
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; L=$R/Saved/RunningGear/logs/unit.log
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $R/RTS_Survival.uproject -nullrhi -unattended -nosound -nop4 -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -ExecCmds="Automation RunTests RTS.Vehicles.RunningGear;Quit" -abslog="$L" >/dev/null 2>&1
echo "exit $?"; grep -E "LogAutomationController|RunningGear" $L | cut -c1-260 | tail -40
