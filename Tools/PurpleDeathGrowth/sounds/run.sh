#!/bin/sh
# Purple Death sounds, without a graphics card and silent on the speakers.
# usage: run.sh assets                 imports the waves and fills DA_PurpleDeathSounds
#        run.sh tests [filter]         automation tests (default RTS.PurpleDeath)
#        run.sh play <script> <name> [fps] plays a growth script on the test map with the sound mixer running in step with the game
# Development build: DebugGame may be older than the sound classes.
# "play" must not use -benchmark: the engine makes no audio device then and nothing plays.
# It needs 30 frames a second: the silent mixer always renders 1/30 s of sound per frame. Another number (30.3) makes the
# sound clock run fast on purpose, to see the beat catch up.
# Judge the beat only of a body near the centre of the map: without a graphics card the engine hears from there, and a loop
# far from it starts 1.6 s late (sound.txt has the heart there, sound_swap.txt the nest). read_play.py reads the log.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; OUT=$R/Saved/Paris/living/pd_sound; mkdir -p $OUT/logs
E=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe
LOCK="python $R/Source/Tools/ParisMap/run_locked.py ue paris-living --wait 180 --"
COMMON="-unattended -nosplash -nullrhi -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate"
clean() { sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-400; }
case "$1" in
assets) LOG=$OUT/logs/assets.log
  $LOCK $E $R/RTS_Survival.uproject -run=pythonscript -script=$R/Source/Tools/PurpleDeathGrowth/sounds/pd_sound_assets.py $COMMON -NoSound -abslog=$LOG > /dev/null 2>&1
  echo "exit $?"; grep -E "PDSND|LogPython: Error|Fatal" $LOG | clean ;;
tests) LOG=$OUT/logs/tests.log
  $LOCK $E $R/RTS_Survival.uproject "-ExecCmds=Automation RunTests ${2:-RTS.PurpleDeath}; Quit" $COMMON -nosound -abslog=$LOG > /dev/null 2>&1
  echo "exit $?"; grep -E "LogAutomationController.*(Error|Result=|Warning)|LogAutomationController: .*(voices|swells|minute|cost)|Fatal|Assertion" $LOG | clean ;;
play) LOG=$OUT/logs/$3.log
  $LOCK $E $R/RTS_Survival.uproject /Game/RTS_Survival/Environment/PurpleDeathGrowth/Tests/PD_TestMap -game $COMMON -deterministicaudio -UseFixedTimeStep -FixedSeed -fps=${4:-30} \
    "-LogCmds=LogPurpleDeathSound VeryVerbose" -PurpleDeathScript=$2 -PurpleDeathOut=$OUT/$3 -abslog=$LOG > /dev/null 2>&1
  echo "exit $?" ;;
esac
