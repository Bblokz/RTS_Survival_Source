#!/bin/bash
# unit_tests.sh : RTS.Vehicles.RunningGear on the DebugGame build
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; L=$R/Saved/WheelFleet/logs/unit.log
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" $R/RTS_Survival.uproject -nullrhi -unattended -nosound -nop4 -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -ExecCmds="Automation RunTests RTS.Vehicles.RunningGear;Quit" -abslog="$L" >/dev/null 2>&1
echo "exit $?"; grep -E "Result=|LogAutomationController: (Error|Warning)" $L | sed 's/.*LogAutomationController: //' | cut -c1-240
