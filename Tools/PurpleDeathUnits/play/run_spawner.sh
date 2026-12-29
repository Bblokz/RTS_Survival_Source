#!/bin/bash
# Enters the three units in RTS_BP_RTSAsyncSpawner while holding the lock that everybody takes for that Blueprint.
ROOT=D:/UE5Projects/RTS_Survival
FILE=$ROOT/Content/RTS_Survival/Blueprints/Player/RTS_BP_RTSAsyncSpawner.uasset
# A game or editor that has the Blueprint open makes the save fail (error 32), so say who it is and stop.
HELD=$(powershell -NoProfile -ExecutionPolicy Bypass -File $ROOT/Source/Tools/UnitDescriptions/file_holders.ps1 $FILE | tr -d '\r' | sed 's/^[^:]*: *//')
[ -z "$HELD" ] || { echo "the spawner Blueprint is open in process $HELD; nothing changed"; exit 2; }
LOCK=D:/UE5Projects/RTS_Survival/Saved/AgentLocks/async_spawner.lockdir
for i in $(seq 120); do mkdir $LOCK 2>/dev/null && break; [ $i = 120 ] && { echo "async_spawner is taken"; exit 1; }; sleep 10; done
echo "pd-units-play $(date)" > $LOCK/owner.txt
trap 'rm -f $LOCK/owner.txt; rmdir $LOCK' EXIT
PDP_STEPS=spawner bash D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathUnits/play/run_py.sh build_blueprints.py
