#!/bin/bash
# run_cmdlet.sh <script.py> <log name> [args]   one python file in a commandlet without the graphics card (DebugGame, under the Paris lock).
# ATMO_COPY=1: works on a private copy of Coop_Paris (/Game/.../Paris/Atmosphere/TMP_ParisAtmo), made before and deleted afterwards.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; L=$R/Saved/Paris/atmo/logs/$2.log
COPY=$R/Content/RTS_Survival/Maps/COOP/TMP_ParisAtmo.umap
[ -n "$ATMO_COPY" ] && { cp $R/Content/RTS_Survival/Maps/COOP/Coop_Paris.umap $COPY || exit 1; }
python $R/Source/Tools/ParisMap/run_locked.py ue paris-atmosphere -- \
 "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" $R/RTS_Survival.uproject \
 -run=pythonscript -script="$1 $3" -unattended -nosound -nosplash -nullrhi -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate \
 -abslog=$L > $R/Saved/Paris/atmo/logs/$2.lock.txt 2>&1
echo "exit $? $L"
[ -n "$ATMO_COPY" ] && rm -f $COPY
grep -E "PARATMO|ATM_BUILD|LogPython: Error|RTS_IMPACT_VFX_AUTHORING|Traceback|Fatal" $L | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-600 | tail -${LINES_MAX:-60}
