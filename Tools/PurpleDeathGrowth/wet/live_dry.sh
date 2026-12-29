#!/bin/bash
# Tests every way out of live.sh on copies in a temporary folder; Unreal never starts and no asset of the project is touched.
if [ "$1" = fake ]; then      # sourced by live.sh: the two long steps are replaced
  spoil() { for f in $NEW $(echo $FILES | cut -d' ' -f1-${1:-99}); do echo changed >> $C/$f; done; }
  build() { case $LIVE_FAKE in
      build) spoil 7; echo 'PDASSETS {"errors": ["x"]' > $LOG;; crash) spoil 3;; term) spoil 5; kill -TERM $$; sleep 1;; kill) spoil 5; kill -KILL $$;;
      held) spoil; echo 'PDASSETS {"errors": ["x"]' > $LOG; python $T/wet/live_dry_hold.py $C/$(echo $FILES | cut -d' ' -f1) 5 & sleep 2;;
      *) spoil; echo 'PDASSETS {"errors": []' > $LOG;; esac; }
  users() { case $LIVE_FAKE in wires) printf 'SP_DONE bad=2\nCOMPILE_OK\n';; compile) printf 'SP_DONE bad=0\nCOMPILE_BAD\n';; nothing) echo "compile: NO RESULT";; *) printf 'SP_DONE bad=0\nCOMPILE_OK\n';; esac > $L/live_users.log; }
  return
fi
R=D:/UE5Projects/RTS_Survival; W=$R/Source/Tools/PurpleDeathGrowth/wet; X=$1; SET=$2; REAL=$R/Content/RTS_Survival/Environment/PurpleDeathGrowth/Materials
[ -n "$X" ] || { echo "usage: live_dry.sh <empty temporary folder> [coats]"; exit 1; }
real() { (cd $REAL && sha256sum M_PD_*Wet.uasset Functions/*.uasset Organisms/*Wet.uasset M_PD_VehicleCoat.uasset | sha256sum); }
hashes() { (cd $X/$1/C && find . -type f | sort | xargs sha256sum | sha256sum); }
fresh() { mkdir -p $X/$1/C/Functions $X/$1/C/Organisms $X/$1/L; (cd $REAL; for f in M_PD_GroundWet M_PD_DetailWet M_PD_VehicleCoat Functions/MF_PD_Skin Functions/MF_PurpleDeathCoat $([ "$SET" = coats ] || echo M_PD_RubbleCoat); do cp $f.uasset $X/$1/C/$f.uasset; done; cp Organisms/*Wet.uasset $X/$1/C/Organisms/); }
go() { LIVE_C=$X/$1/C LIVE_L=$X/$1/L LIVE_FAKE=$1 LIVE_STATUS=${2:-AWAY} LIVE_TRIES=10 bash $W/live.sh ${3:-$SET} > $X/$1/out.txt 2>&1; echo "exit $?" >> $X/$1/out.txt; }
before=$(real)
for case in build crash term held wires compile nothing kill good playtest heldfirst; do
  fresh $case; a=$(hashes $case); want=same
  case $case in
    playtest) go $case PLAYTESTING;;
    heldfirst) python $W/live_dry_hold.py $X/$case/C/$([ -n "$SET" ] && ([ $SET = coats ] && echo M_PD_VehicleCoat || { [ $SET = veins_norubble ] && echo Functions/MF_PD_Skin || echo M_PD_RubbleCoat; }) || echo Organisms/MI_PD_BoilWet).uasset 6 & sleep 2; go $case; wait;;
    kill) go $case; [ "$(hashes $case)" != "$a" ] && echo "kill: half done, as expected"; go $case AWAY; grep -h "cut off" $X/kill/out.txt; go $case AWAY back;;
    *) go $case;; esac
  [ $case = good ] && want=other
  [ "$(hashes $case)" = "$a" ] && is=same || is=other
  [ $is = $want ] && r=PASS || r=FAIL
  echo "$r $case: files $is, $(grep -hE 'FAILED|BACK|held|nothing changed|LIVE saved|exit' $X/$case/out.txt | sed "s|$X||g" | tr '\n' ';'), open mark: $([ -f $X/$case/L/live_open.txt ] && echo yes || echo no)"
done
[ "$(real)" = "$before" ] && echo "PASS the project's own files are untouched" || echo "FAIL project files changed"
