#!/bin/bash
# ed.sh <script.py> <log> [NAME=value ...]   a throwaway DebugGame editor that ends itself; nothing is saved. DEV=1: Development. KIND=ue (default): no graphics. KIND=gpu: with the graphics card
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; SCRIPT=$1; L=V:/RR_Velbert/workshop/logs/$2.log
if [ "$3" != inside ]; then
  N=$2; shift 2; for kv in "$@"; do export "$kv"; done
  exec python $R/Source/Tools/VelbertMap/run_locked.py ${KIND:-ue} vel-workshop --wait 240 $([ -z "$DEV" ] && echo --debuggame) -- sh $R/Source/Tools/VelbertMap/workshop/ed.sh "$SCRIPT" "$N" inside
fi
MODE="-nullrhi"; [ "${KIND:-ue}" = gpu ] && MODE="-windowed -ResX=1600 -ResY=900"
D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$([ -z "$DEV" ] && echo UnrealEditor-Win64-DebugGame.exe || echo UnrealEditor.exe) $R/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" \
 -ExecCmds="py $R/Source/Tools/VelbertMap/workshop/$SCRIPT" -unattended -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate $MODE -abslog=$L &
PID=$!; W=0
while kill -0 $PID 2>/dev/null; do
  sleep 5; W=$((W+5))
  if [ $W -ge ${LIMIT:-1500} ]; then echo "timeout, ending own editor $PID"; taskkill //F //PID $(cat /proc/$PID/winpid) 2>/dev/null; break; fi
done
[ "${KIND:-ue}" = gpu ] && rm -f "$R/Content/RTS_Survival/Blueprints/Environment/Velbert/Workshop/TMP_VelWorkshopPics.umap"      # the private map copy of the pictures
echo "ended after ${W}s"; grep -aE "WSP |LogPython: Error|Fatal|RTS_Survival.*Error" $L | sed 's/.*WSP //' | cut -c1-300 | tail -${LINES_OUT:-120}
