#!/bin/bash
# Compiles materials for the graphics card of the game (SM6) without using the graphics card, and counts the errors: must be 0. A material that fails is default grey in
# the game, and no other run with -nullrhi says so. Fills the shader cache only, saves no asset. sp_run.sh calls it:
#   compile         all M_PD_*, MI_PD_* of Materials/Organisms. SP_FOLDER=Tests/Models: another folder of PurpleDeathGrowth (sp_broken.py makes a bad material there, to test this test)
#   compile_users   every material that uses a function of the Purple Death, with its instances: the list that sp_wiring.py has just written
R=D:/UE5Projects/RTS_Survival
LOG=$R/Saved/Paris/death2/models/compile_$$.log          # one each: two checks at the same time read each other's log before
ls -t $R/Saved/Paris/death2/models/compile_*.log 2>/dev/null | tail -n +6 | while read -r old; do rm -f "$old" 2>/dev/null; done
ERRORS="Failed to compile|Default Material will be used in game|Missing function input|Missing function output"
G=$R/Content/RTS_Survival/Environment/PurpleDeathGrowth
if [ "$1" = users ]; then LIST=$(cat $R/Saved/Paris/death2/models/function_users.txt | tr -d '\r'); else LIST="$G/${SP_FOLDER:-Materials/Organisms}/M*_PD_*.uasset"; fi
INI=""; SECTIONS=""; n=0
set -f
for one in $LIST; do n=$((n+1)); INI="$INI${INI:+,}[PDCheck$n]:Map=$one"; SECTIONS="$SECTIONS${SECTIONS:++}PDCheck$n"; done      # one section each: a section holds one entry on the command line
rm -f $LOG
D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/${EXE:-UnrealEditor}-Cmd.exe $R/RTS_Survival.uproject -run=DerivedDataCache -fill -TargetPlatform=Windows -MAPINISECTION=$SECTIONS \
  "-ini:Editor:$INI" -unattended -nosplash -nullrhi -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "compile: exit $?, $(date +%H:%M:%S)"
grep -aE "$ERRORS" $LOG | cut -c1-300 | sort -u | head -20
ASKED=$(grep -aoE "[0-9]+ packages to load from command line" $LOG | cut -d' ' -f1); DONE=$(grep -aoE "Materials Translated: +[0-9]+" $LOG | grep -oE "[0-9]+$"); BAD=$(grep -acE "$ERRORS" $LOG)
if [ -z "$ASKED" ] || [ "$ASKED" -lt "$n" ] || ! grep -aq "BeginCacheTime=" $LOG; then echo "compile: NO RESULT, see $LOG"; exit 1; fi      # a crash must not read as "no errors"
echo "compile: $ASKED materials asked, $DONE translated, errors=$BAD"
[ "$BAD" = 0 ] && echo "COMPILE_OK" || echo "COMPILE_BAD"
