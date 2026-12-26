#!/bin/sh
# after_restart.sh          for after the restart of the PC (a dead editor locks both files until then):
#   two rows (Squad_Pol_Rifles, Squad_Pol_Support) in RTS_BP_RTSAsyncSpawner, two faces (PolishLeader, PolishFighter) in W_BP_Portrait.
#   Adds only what is missing, checks the saved files in a second process. Exit 0 = both are in; 3 = a program holds a file; 1 = see the log.
# after_restart.sh wait 45 [dev|dbg]  the same, but one process stays loaded for at most 45 minutes and saves each file in its first free moment;
#                           (dev or dbg = which slot; without it the one that is free). The read-back always runs in a Development slot.
#                           starts again from fresh if somebody else saved a file meanwhile
# after_restart.sh test     the same on copies in Squads/Pol/Test, which it removes again; the originals are only read
ROOT=D:/UE5Projects/RTS_Survival; T=$ROOT/Source/Tools/WarsawMap/poles; B=$ROOT/Content/RTS_Survival/Blueprints; L=$ROOT/Saved/Warsaw/poles/logs
CONF=dbg
step() { POLES_DO=$1 sh $T/run_headless.sh $T/after_restart.py after_restart_$1$2 $CONF > $L/after_restart_$1$2.txt 2>&1; cat $L/after_restart_$1$2.txt; grep -q "POLES DONE OK" $L/after_restart_$1$2.txt; }
if [ "$1" = "test" ]; then
  export POLES_COPY=1; CONF=${2:-dbg}
  step apply 1 && step verify 1 && step apply 2; OK=$?; step clean 1; exit $OK
fi
if [ "$1" = "wait" ]; then
  CONF=$3
  if [ -z "$CONF" ]; then
    CONF=dbg; K=$ROOT/Saved/Paris/locks; [ $(ls $K/dbg*.owner 2>/dev/null | wc -l) -ge 3 ] || ls $K | grep -q ticket_dbg && [ $(ls $K/ue*.owner 2>/dev/null | wc -l) -lt 3 ] && CONF=dev
  fi
  echo "slot: $CONF"
  export POLES_UNTIL=$(( $(date +%s) + 60 * ${2:-45} ))
  while :; do
    step apply && { step verify; exit $?; }
    grep -q "CHANGED ON DISK" $L/after_restart_apply.txt && [ $(date +%s) -lt $POLES_UNTIL ] || exit 3
  done
fi
HELD=$(python $T/who_holds.py $B/Player/RTS_BP_RTSAsyncSpawner.uasset $B/GameUI/Announcer/W_BP_Portrait.uasset); echo "$HELD"
echo "$HELD" | grep -q "([0-9]" && { echo "still open in the programs above; nothing done"; exit 3; }
step apply && step verify
