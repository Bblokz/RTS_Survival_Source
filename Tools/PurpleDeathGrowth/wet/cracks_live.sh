#!/bin/bash
# The one save of the light in the cracks into the game's files: M_PD_Spine, MI_PD_Bulge_L and the new texture T_PD_Bulge_L_Crack. Only after the trial was judged.
# usage: PD_CRACK_GLOW=<strength> run_locked.py ue pd-look --debuggame --wait 240 -- bash cracks_live.sh
#        bash cracks_live.sh back      after a hard kill: puts back what cracks_open.txt names
# Every way out except the last line puts the old files back.
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/PurpleDeathGrowth; L=$R/Saved/Paris/death2/look; C=$R/Content/RTS_Survival/Environment/PurpleDeathGrowth/Materials/Organisms
FILES="M_PD_Spine.uasset MI_PD_Bulge_L.uasset"; NEW=Textures/T_PD_Bulge_L_Crack.uasset; OPEN=$L/cracks_open.txt; LOG=$L/cracks_live.log; B=$L/backup/cracks_$(date +%m%d_%H%M%S)
export PATH=/usr/bin:/mingw64/bin:$PATH MSYS_NO_PATHCONV=1
back() {
  local from=$1 left f t
  for t in $(seq 150); do left=""; for f in $FILES; do cmp -s $from/$f $C/$f || { cp $from/$f $C/$f 2>/dev/null && cmp -s $from/$f $C/$f; } || left="$left $f"; done
    [ -e $from/had_texture ] || rm -f $C/$NEW 2>/dev/null; [ -e $from/had_texture ] || [ ! -e $C/$NEW ] || left="$left $NEW"
    [ -z "$left" ] && break; sleep 2; done
  [ -z "$left" ] && { rm -f $OPEN; echo "BACK complete"; } || echo "BACK INCOMPLETE, run 'cracks_live.sh back':$left"
}
if [ "$1" = back ]; then [ -f $OPEN ] && back "$(cat $OPEN)" || echo "nothing is open"; exit; fi
[ -f $OPEN ] && { echo "an earlier save was cut off: run 'back' first; nothing changed"; exit 1; }
[ -n "$PD_CRACK_GLOW" ] || { echo "no strength given; nothing changed"; exit 1; }
S=$(powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r'); echo "status $S $(date +%H:%M)"
case "$S" in AWAY*|WORKING*) ;; *) echo "nothing changed"; exit 1;; esac
for f in $FILES; do (exec 3<>$C/$f) 2>/dev/null || { echo "held: $f; nothing changed"; exit 1; }; done
mkdir -p $B; for f in $FILES; do cp -p $C/$f $B/$f && cmp -s $C/$f $B/$f || { echo "no copy of $f; nothing changed"; exit 1; }; done
[ -e $C/$NEW ] && cp -p $C/$NEW $B/ && touch $B/had_texture
echo $B > $OPEN; GOOD=0; WHY="ended early"
trap 'trap "" HUP INT TERM; [ $GOOD = 1 ] || { echo "FAILED: $WHY"; back $B; exit 1; }' EXIT
trap 'WHY="stopped by a signal"; exit 1' HUP INT TERM
rm -f $LOG
PD_CRACK=live D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe $R/RTS_Survival.uproject -run=pythonscript -script=$T/build_crack_light.py \
  -unattended -nosplash -nullrhi -nosound -NoLiveCoding -AllowCommandletRendering -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
grep -a PDCRACK $LOG | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-300
grep -aq "PDCRACK_DONE live=True fails=0" $LOG || { WHY=build; exit 1; }
[ -s $C/$NEW ] || { WHY="no texture"; exit 1; }
for try in 1 2; do SP_INSIDE=1 bash $R/Source/Tools/ParisMap/spines/sp_run.sh sp_wiring.py compile compile_users > $L/cracks_users.log 2>&1; grep -q "NO RESULT" $L/cracks_users.log || break; done
tail -14 $L/cracks_users.log
grep -q "^SP_DONE bad=0" $L/cracks_users.log || { WHY="open wires"; exit 1; }
[ "$(grep -c '^COMPILE_OK' $L/cracks_users.log)" = 2 ] || { WHY=compile; exit 1; }
GOOD=1; rm -f $OPEN; (cd $C && sha256sum $FILES $NEW); echo "LIVE saved $(date +%H:%M), copy of before in $B"
