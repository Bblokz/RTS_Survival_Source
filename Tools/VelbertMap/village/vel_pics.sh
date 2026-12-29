#!/bin/sh
# vel_pics.sh [names joined by +]; FALL=1 runs vel_fall_pics.py instead: vel_pics_ue.py in a throwaway editor with the graphics card; log V:/RR_Velbert/village/logs/pics.log
#   python ../run_locked.py gpu vel-village --debuggame -- sh vel_pics.sh     (never the map lane: that is terrain's; the stills open a scratch copy of the map)
export MSYS_NO_PATHCONV=1 SHOTS=$1
R=D:/UE5Projects/RTS_Survival; L=V:/RR_Velbert/village/logs/pics.log
PY=vel_pics_ue.py; MAP=/Engine/Maps/Templates/Template_Default
[ -n "$FALL" ] && { PY=vel_fall_pics.py; MAP=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall; L=V:/RR_Velbert/village/logs/fall_pics.log; }
mkdir -p V:/RR_Velbert/village/ue
M=$R/Content/RTS_Survival/Maps/GerMissions; X=$M/Ger_Velbert/Scratch
if [ -z "$FALL" ]; then                                         # own copy of the saved map, made here if it is not there yet, deleted at the end
  mkdir -p $X; [ -f $X/Village_Scratch.umap ] || cp $M/Ger_Velbert.umap $X/Village_Scratch.umap || exit 1
fi
E=UnrealEditor-Win64-DebugGame.exe; [ -n "$DEV" ] && E=UnrealEditor.exe
D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$E $R/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=$MAP" -ExecCmds="py ${SCRIPT:-$R/Source/Tools/VelbertMap/village/$PY}" -unattended -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -ResX=1600 -ResY=900 -abslog=$L &
PID=$!; W=0
while kill -0 $PID 2>/dev/null; do
  sleep 5; W=$((W+5))
  if [ $W -ge 1500 ]; then echo "timeout, ending own editor $PID"; taskkill //F //PID $(cat /proc/$PID/winpid) 2>/dev/null; break; fi
done
echo "ended after ${W}s"; grep -E "VEL_VIL_PIC|Traceback|Fatal|Error: .*VEL_" $L | cut -c1-900 | tail -20
[ -z "$FALL" ] && { rm -f $X/Village_Scratch.umap; rmdir $X 2>/dev/null; }
[ -z "$FALL$SHOTS" ] && FALL=1 sh "$0"                    # a full round: stills, then the falling houses, in one turn of the graphics card
exit 0
