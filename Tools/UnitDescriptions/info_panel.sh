#!/bin/sh
# Pictures of the panel that opens on the info button of a selected unit: a truck, a building that trains, a squad and the
# first unit of a mixed selection. In Saved/UnitDescriptions/info_*.png. Needs the graphics card.     usage: info_panel.sh [dev]
export MSYS_NO_PATHCONV=1
ROOT=D:/UE5Projects/RTS_Survival
BIN=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64
OUT=$ROOT/Saved/UnitDescriptions; SHOTS=$ROOT/Saved/UISnapshot
EXE=$BIN/UnrealEditor-Win64-DebugGame-Cmd.exe; CFG=--debuggame
if [ "$1" = "dev" ]; then EXE=$BIN/UnrealEditor-Cmd.exe; CFG=; fi

# photograph <name> <map> [extra switch]
photograph() {
  LOG=$OUT/logs/info_panel_$1.log
  rm -f $SHOTS/units_1080p.png $SHOTS/trainer_1080p.png
  python $ROOT/Source/Tools/ParisMap/run_locked.py gpu unit-descriptions $CFG -- "$EXE" $ROOT/RTS_Survival.uproject \
    /Game/RTS_Survival/Maps/UnitTests/$2 -game -unattended -nosplash -nosound -RenderOffscreen -windowed \
    -ResX=1920 -ResY=1080 -ForceRes -UISnapshot -UISnapshotHoverPortrait $3 -UISnapshotHeight=1080 -UISnapshotDelay=35 \
    -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > "$LOG.queue" 2>&1
  echo "info $1 exit=$?"
  for step in units trainer; do [ -f $SHOTS/${step}_1080p.png ] && cp $SHOTS/${step}_1080p.png $OUT/info_$1_$step.png; done
  grep -o "UISNAPSHOT selected.*" $LOG
}
photograph truck Test_TrainingUI -UISnapshotNonTrainer
photograph squad RTS_ToCopySmall -UISnapshotNonTrainer
photograph mixed RTS_ToCopySmall
