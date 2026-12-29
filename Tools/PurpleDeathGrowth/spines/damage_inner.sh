#!/bin/bash
# Called by damage.sh inside one slot. usage: damage_inner.sh <rounds> <settings>: 0 = as today, 1 = fixed line of sight, slow = fixed, with the pauses of scythes and quills SLOW times as long
R=D:/UE5Projects/RTS_Survival; O=$R/Saved/PurpleFaction/units/spines/runs; export MSYS_NO_PATHCONV=1
for r in $1; do for v in ${2:-1 0}; do
  N=dmg_hull${v}_$r; mkdir -p $O/$N; MORE=(-PurpleDeathAimAtHull=$v)
  [ $v = slow ] && MORE=(-PurpleDeathAimAtHull=1 -PurpleDeathSpinePause=$SLOW)
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" $R/RTS_Survival.uproject /Game/RTS_Survival/Maps/COOP/Coop_Paris \
    -game -unattended -nosound -nosplash -NoLiveCoding -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate -benchmark -fps=30 -PurpleDeathDifficulty=${LEVEL:-1} -PurpleDeathAmbush=1 "${MORE[@]}" \
    "-ExecCmds=r.VSync 0, t.MaxFPS 0" -PurpleDeathScript=$R/Source/Tools/PurpleDeathGrowth/spines/scripts/paris_attack.txt -PurpleDeathOut=$O/$N -abslog=$O/$N.log > /dev/null 2>&1
done; done
