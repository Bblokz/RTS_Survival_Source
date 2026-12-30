#!/bin/bash
# Called by damage.sh inside one slot. men0 | men1, mix0 | mix1, run0 | run1 = fights with infantry, without and with bScytheThrowsDown (scripts/paris_men*.txt, read with men.py). usage: damage_inner.sh <rounds> <settings>: 0 = as today, 1 = fixed line of sight, slow = fixed, with the pauses of scythes and quills SLOW times as long
R=D:/UE5Projects/RTS_Survival; O=$R/Saved/PurpleFaction/units/spines/runs; export MSYS_NO_PATHCONV=1
for r in $1; do for v in ${2:-1 0}; do
  N=dmg_hull${v}_$r; MORE=(-PurpleDeathAimAtHull=$v); FIGHT=paris_attack
  case $v in m*|run*) N=inf_${v}_$r; MORE=(-PurpleDeathScytheThrows=${v#???}); FIGHT=paris_men_${v%?};; esac
  mkdir -p $O/$N; SCRIPT=$R/Source/Tools/PurpleDeathGrowth/spines/scripts/$FIGHT.txt
  case $v in run*) python $R/Source/Tools/PurpleDeathGrowth/spines/vary_run.py $r $O/$N/script.txt; SCRIPT=$O/$N/script.txt;; esac
  [ $v = slow ] && MORE=(-PurpleDeathAimAtHull=1 -PurpleDeathSpinePause=$SLOW)
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" $R/RTS_Survival.uproject /Game/RTS_Survival/Maps/COOP/Coop_Paris \
    -game -unattended -nosound -nosplash -NoLiveCoding -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate -benchmark -fps=30 -PurpleDeathDifficulty=${LEVEL:-1} -PurpleDeathAmbush=1 "${MORE[@]}" \
    "-ExecCmds=r.VSync 0, t.MaxFPS 0" -PurpleDeathScript=$SCRIPT -PurpleDeathOut=$O/$N -abslog=$O/$N.log > /dev/null 2>&1
done; done
