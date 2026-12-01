#!/bin/sh
# Launches sink_death_pie_test.py in a throwaway -nullrhi editor on RTS_ToCopySmall (never Ger_Berlin). Quits by itself.
export MSYS_NO_PATHCONV=1
LOG=D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/logs/sink_death_pie_$(date +%m%d_%H%M).log
mkdir -p D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/logs D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/coord
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" -ExecCmds="py D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/newpois/sink_death_pie_test.py" -nullrhi -unattended -nosplash -NoSound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -abslog=$LOG
echo "exit $? log $LOG"
