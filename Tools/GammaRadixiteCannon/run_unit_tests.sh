#!/bin/sh
# Headless unit tests of the weapon data, expansion veterancy and expansion data.  usage: run_unit_tests.sh [filter]
LOG="D:/UE5Projects/RTS_Survival/Saved/GammaCannon/unit_tests.log"
export MSYS_NO_PATHCONV=1
. "$(dirname "$0")/own_settings.sh"
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" \
  D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -unattended -nullrhi -nosound -nosplash -DisablePlugins=Fab -NoLiveCoding \
  -ExecCmds="Automation RunTests ${1:-RTS.Weapons.VariantBatch}; Quit" -GameUserSettingsINI="$OWN_SETTINGS" -abslog=$LOG > /dev/null 2>&1
grep -E "Test Completed|Result=\{?Fail|LogAutomationController: Error|TEST COMPLETE" $LOG | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-260
