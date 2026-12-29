#!/bin/bash
# The one save of the wet look into the files the game uses. Only after the coordinator's yes; the trial must have been judged first.
# usage: run_locked.py build pd-look --wait 240 -- bash live.sh        ("build" = all Development slots, so no Development game of the project runs beside it)
#        a part only: live.sh coats | veins | veins_nohouse | veins_norubble | cheap | dusk
#        bash live.sh back       after a hard kill (power, task manager): puts back what live_open.txt names
# Order: owner's status, copy of the present files, none of them held, build + save, wires and compile of every user of the functions.
# Every way out except the last line puts the copy back, so the game never keeps half of a version. live_dry.sh tests the ways out on copies.
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/PurpleDeathGrowth; L=${LIVE_L:-$R/Saved/Paris/death2/look}
C=${LIVE_C:-$R/Content/RTS_Survival/Environment/PurpleDeathGrowth/Materials}
A=${LIVE_A:-$R/Saved/Paris/death2/look/approved}   # the script as it was judged in the trial, not the one being worked on
STEPS=ground,skin,detail,organism,coat,vehicle; NEW=""      # NEW = files that must not exist yet; putting back means removing them
SET=${1:-all}; NAMES="M_PD_GroundWet.uasset M_PD_DetailWet.uasset M_PD_VehicleCoat.uasset Functions/MF_PD_Skin.uasset Functions/MF_PurpleDeathCoat.uasset Organisms/M_PD_OrganismWet.uasset Organisms/MI_PD_*Wet.uasset"; LEAST=19
case $SET in      # parts, each from the script as it was judged for that part
  coats) A=$R/Saved/Paris/death2/look/approved_coats; STEPS=vehicle,rubble; NEW=M_PD_RubbleCoat.uasset; NAMES=M_PD_VehicleCoat.uasset; LEAST=1;;
  veins) A=$R/Saved/Paris/death2/look/approved_veins; STEPS=skin,coat,rubble; NAMES="Functions/MF_PD_Skin.uasset Functions/MF_PurpleDeathCoat.uasset M_PD_RubbleCoat.uasset"; LEAST=3;;
  veins_nohouse) A=$R/Saved/Paris/death2/look/approved_veins; STEPS=skin,rubble; NAMES="Functions/MF_PD_Skin.uasset M_PD_RubbleCoat.uasset"; LEAST=2;;
  veins_norubble) A=$R/Saved/Paris/death2/look/approved_veins; STEPS=skin,coat; NAMES="Functions/MF_PD_Skin.uasset Functions/MF_PurpleDeathCoat.uasset"; LEAST=2;;
  cheap) A=$R/Saved/Paris/death2/look/approved_cheap; STEPS=ground,skin,coat,vehicle,rubble; NAMES="M_PD_GroundWet.uasset M_PD_VehicleCoat.uasset M_PD_RubbleCoat.uasset Functions/MF_PD_Skin.uasset Functions/MF_PurpleDeathCoat.uasset"; LEAST=5;;
  dusk) A=$R/Saved/Paris/death2/look/approved_dusk; STEPS=ground,skin,coat,vehicle,rubble; NAMES="M_PD_GroundWet.uasset M_PD_VehicleCoat.uasset M_PD_RubbleCoat.uasset Functions/MF_PD_Skin.uasset Functions/MF_PurpleDeathCoat.uasset"; LEAST=5;;
  all|back) ;; *) echo "unknown part $SET"; exit 1;;
esac
B=$L/backup/live_$(date +%m%d_%H%M%S); LOG=$L/live.log; OPEN=$L/live_open.txt; TRIES=${LIVE_TRIES:-150}
export PATH=/usr/bin:/mingw64/bin:$PATH MSYS_NO_PATHCONV=1
put_back() {   # $1 = folder of the copy. Tries for 5 minutes, because a game may hold a file for a while.
  local files left f; files=$(cd $1 && find . -name '*.uasset' | sed 's|^\./||')
  [ -z "$files" ] && { echo "no copy in $1"; return 1; }
  for t in $(seq $TRIES); do left=""; for f in $files; do cmp -s $1/$f $C/$f || { cp $1/$f $C/$f 2>/dev/null && cmp -s $1/$f $C/$f; } || left="$left $f"; done; [ -z "$left" ] && break; sleep 2; done
  for f in $(cat $1/new.txt 2>/dev/null); do for t in $(seq $TRIES); do rm -f $C/$f 2>/dev/null; [ -e $C/$f ] || break; sleep 2; done; [ -e $C/$f ] && left="$left $f"; done
  if [ -z "$left" ]; then rm -f $OPEN; echo "BACK complete: all files are those of $1"; else echo "BACK INCOMPLETE, run 'live.sh back':$left"; return 1; fi
}
if [ "$1" = back ]; then [ -f $OPEN ] || { echo "nothing is open"; exit 0; }; put_back "$(cat $OPEN)"; exit; fi
[ -f $OPEN ] && { echo "an earlier save was cut off: run 'live.sh back' first; nothing changed"; exit 1; }
STATUS=${LIVE_STATUS:-$(powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r')}
echo "status $STATUS $(date +%H:%M)"
case "$STATUS" in AWAY*|WORKING*) ;; *) echo "nothing changed"; exit 1;; esac
FILES=$(cd $C && ls $NAMES)
[ "$(echo $FILES | wc -w)" -ge $LEAST ] || { echo "a file is missing; nothing changed"; exit 1; }
for f in $NEW; do [ -e $C/$f ] && { echo "$f exists already; nothing changed"; exit 1; }; done
for f in $FILES; do (exec 3<>$C/$f) 2>/dev/null || { echo "held: $f; nothing changed"; exit 1; }; done
for f in $FILES; do mkdir -p $B/$(dirname $f) && cp -p $C/$f $B/$f && cmp -s $C/$f $B/$f || { echo "no copy of $f; nothing changed"; exit 1; }; done
echo $NEW > $B/new.txt && echo "$B" > $OPEN || exit 1
(cd $A && sha256sum *)
GOOD=0; WHY="ended early"
trap 'trap "" HUP INT TERM; [ $GOOD = 1 ] || { echo "FAILED: $WHY $(date +%H:%M)"; put_back $B; exit 1; }' EXIT
trap 'WHY="stopped by a signal"; exit 1' HUP INT TERM
build() {
  PD_LIVE=1 PD_ONLY=$STEPS D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe \
    $R/RTS_Survival.uproject -run=pythonscript -script=$A/build_wet_look.py -unattended -nosplash -nullrhi -nosound -NoLiveCoding -AllowCommandletRendering \
    -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
}
users() { SP_INSIDE=1 SP_CONFIG=dev bash $R/Source/Tools/ParisMap/spines/sp_run.sh sp_wiring.py compile_users > $L/live_users.log 2>&1; }
[ -n "$LIVE_FAKE" ] && . $T/wet/live_dry.sh fake
rm -f $LOG $L/live_users.log
build
grep PDASSETS $LOG | cut -c1-3000
grep -q 'PDASSETS {"errors": \[\]' $LOG || { WHY=build; exit 1; }
for f in $FILES; do cmp -s $B/$f $C/$f && echo "same as before: $f"; done
grep -qE "Failed to compile|Default Material will be used" $LOG && { WHY="compile in the build"; exit 1; }
for f in $NEW; do [ -s $C/$f ] || { WHY="$f was not made"; exit 1; }; done
for try in 1 2; do users; grep -q "NO RESULT" $L/live_users.log || break; done   # a crash at startup is no verdict: once more
tail -15 $L/live_users.log
grep -q "^SP_DONE bad=0" $L/live_users.log || { WHY="open wires"; exit 1; }
grep -q "^COMPILE_OK" $L/live_users.log || { WHY=compile; exit 1; }
(cd $C && sha256sum $FILES $NEW) > $L/live_sha$([ $SET = all ] || echo _$SET).txt || { WHY="hashes"; exit 1; }
GOOD=1; rm -f $OPEN; echo "LIVE saved $(date +%H:%M), copy of before in $B"
