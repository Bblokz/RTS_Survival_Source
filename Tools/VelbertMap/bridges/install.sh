#!/bin/bash
# bash install.sh [trial|live] [slots]   the road of the four stone bridges: 2 texture sets, 2 material instances, 4 deck meshes. No Blueprint, no collision, no placement.
#   trial   builds the same into Velbert/BridgesTrial, which no map uses
#   (none)  builds into Velbert/Bridges, which the map uses: only in an installation window of `main` (contract section 3). About 3 minutes.
#   slots   as second word: only the material slots of the 4 deck meshes, no import and no geometry
# Refuses while a program holds the files. Keeps the old files and puts them back if anything fails. BRG_FAIL=1 pretends a failure (test of the way back).
export MSYS_NO_PATHCONV=1
cd "$(dirname "$0")" || exit 1
R=D:/UE5Projects/RTS_Survival; LOGS=V:/RR_Velbert/bridges/logs; MODE=${1:-live}; PART=$2
G=/Game/RTS_Survival/Blueprints/Environment/Velbert/Bridges; C=/d/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Velbert/Bridges
if [ "$MODE" = trial ]; then export BRG_HOME=${G}Trial; C=${C}Trial; else unset BRG_HOME; fi
B=/v/RR_Velbert/bridges/before_install_$MODE
export BRG_ONLY=SettsRoad,RoadMud,HighBridge_Deck,BrokenBridge_Deck,NorthBridge1_Deck,NorthBridge2_Deck
OLD="Meshes/SM_VEL_HighBridge_Deck Meshes/SM_VEL_BrokenBridge_Deck Meshes/SM_VEL_NorthBridge1_Deck Meshes/SM_VEL_NorthBridge2_Deck"
NEW="Materials/MI_VEL_BRG_SettsRoad Materials/MI_VEL_BRG_RoadMud $(for t in SettsRoad RoadMud; do for k in BC N ORM; do echo Textures/T_VEL_BRG_${t}_$k; done; done)"
DO=tex,mat,mesh; [ "$PART" = slots ] && { NEW=; DO=slots; B=${B}_slots; }
E=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64
if [ -n "$BRG_DEV" ]; then LANE="-- $E/UnrealEditor-Cmd.exe"; else LANE="--debuggame -- $E/UnrealEditor-Win64-DebugGame-Cmd.exe"; fi          # BRG_DEV=1: the Development lane; needs no class of ours
held() { [ "$MODE" = trial ] || powershell -NoProfile -File held.ps1 | tr -d '\r'; }
S=$(powershell -NoProfile -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r\357\273\277'); echo "status $S"
case "$S" in *HANDS_OFF*) echo "NOT INSTALLED: owner says hands off"; exit 1;; *PLAYTESTING*) [ "$MODE" = trial ] || { echo "NOT INSTALLED: the owner is playing"; exit 1; };; esac
H=$(held); [ -n "$H" ] && { echo "NOT INSTALLED, files held by: $H"; exit 1; }
[ -e "$B" ] && { echo "NOT INSTALLED: $B of an earlier install is still there"; exit 1; }
mkdir -p "$B/Meshes" "$B/Materials" "$B/Textures"
for f in $OLD $NEW; do [ -e "$C/$f.uasset" ] && { cp --preserve=timestamps "$C/$f.uasset" "$B/$f.uasset" || { echo "NOT INSTALLED: no copy of the old state"; exit 1; }; }; done
run() { # <stages> <log>
  BRG_STAGES=$1 python $R/Source/Tools/VelbertMap/run_locked.py ue vel-bridges --wait 90 $LANE \
    $R/RTS_Survival.uproject -run=pythonscript -script=$R/Source/Tools/VelbertMap/bridges/ue_build.py -unattended -nosplash -nosound -nullrhi -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOGS/$2.log > $LOGS/$2_lock.log 2>&1
  grep -aE "VELB|Traceback|LogPython: Error|Error saving" $LOGS/$2.log | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-300
  grep -aq "VELB DONE meshes 4 blueprints 0 bad \[\]" $LOGS/$2.log && ! grep -aqE "Error saving|Traceback" $LOGS/$2.log; }
rm -f $LOGS/install_${MODE}*.log
START=$(date +%s); OK=1
run $DO install_$MODE || OK=0
for f in $OLD $NEW; do [ "$(stat -c %Y "$C/$f.uasset" 2>/dev/null || echo 0)" -ge "$START" ] || { OK=0; echo "not written: $f"; }; done
[ $OK = 1 ] && { run check install_${MODE}_check || OK=0; }          # a second process reads everything from the disk
[ -n "$BRG_FAIL" ] && OK=0
if [ $OK = 1 ]; then echo "INSTALLED ($MODE) in $(($(date +%s) - START)) s: $(echo $OLD $NEW | wc -w) files"; exit 0; fi
H=$(held)
[ -n "$H" ] && { echo "FAILED, old state NOT put back (held by $H); it is in $B"; exit 1; }
for f in $OLD $NEW; do if [ -e "$B/$f.uasset" ]; then cp --preserve=timestamps "$B/$f.uasset" "$C/$f.uasset"; else rm -f "$C/$f.uasset"; fi; done
mv "$B" "${B}_$(date +%H%M%S)"; echo "FAILED, old state put back"; exit 1
