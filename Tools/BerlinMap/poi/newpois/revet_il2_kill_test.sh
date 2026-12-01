#!/bin/sh
# Launches revet_il2_kill_test.py in a throwaway -nullrhi editor on RTS_ToCopySmall (never Ger_Berlin). Quits by itself.
export MSYS_NO_PATHCONV=1
LOG=D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/logs/revet_il2_kill_$(date +%m%d_%H%M).log
mkdir -p D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/logs D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/coord
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" -ExecCmds="py D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/newpois/revet_il2_kill_test.py" -nullrhi -unattended -nosplash -NoSound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -abslog=$LOG
echo "exit $? log $LOG"
