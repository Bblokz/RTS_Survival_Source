#!/bin/bash
# unit_tests.sh : the solver tests RTS.TowPhysics.* without a graphics card.
export MSYS_NO_PATHCONV=1
R=${TOW_PROJECT:-V:/RR_TowBuild}; mkdir -p $R/Saved/TowFleet/logs; L=$R/Saved/TowFleet/logs/unit.log
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" $R/RTS_Survival.uproject -nullrhi -unattended -nosound -nop4 -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -ExecCmds="Automation RunTests RTS.TowPhysics;Quit" -abslog="$L" >/dev/null 2>&1
echo "exit $?"; grep -E "LogAutomationController" $L | cut -c1-260 | tail -40
