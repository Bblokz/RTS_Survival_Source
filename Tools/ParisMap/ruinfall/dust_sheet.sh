#!/bin/sh
# dust_sheet.sh <tag> [timeout s]: dust_sheet.py in a throwaway editor on Coop_Paris; nothing is saved. Inside a gpu slot.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; export DUST_TAG=$1; OUT=$R/Saved/Paris/ruins2/fall/show/$1; mkdir -p $OUT
"${UE_GUI:-D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe}" $R/RTS_Survival.uproject \
 "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/COOP/Coop_Paris" \
 -ExecCmds="py $R/Source/Tools/ParisMap/ruinfall/dust_sheet.py" -unattended -nosplash -nosound -NoLiveCoding \
 -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$OUT/editor.log > /dev/null 2>&1 &
PID=$!; W=0
while kill -0 $PID 2>/dev/null; do sleep 3; W=$((W+3)); if [ $W -ge ${2:-700} ]; then echo timeout; taskkill //F //PID $(cat /proc/$PID/winpid) 2>/dev/null; break; fi; done
echo "after $W s"; grep -E "RUINFALL DUST|Fatal error" $OUT/editor.log | cut -c1-260; ls $OUT | grep -c png
