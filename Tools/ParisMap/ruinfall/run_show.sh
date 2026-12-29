#!/bin/bash
# One game with a window, a house, tank hits, a picture every second frame at a fixed 30 frames a second. GPU slot.
# usage: run_show.sh <tag> <house, for example P2> [more switches: -RTSRuinFallSkip=n -RTSRuinFallAway=cm -RTSRuinFallTurn=degrees]
# CASE=Gallery: one house of every cut, before and after. CASE=Cost: frame times; NOFALL=1 without sections (give the same -RTSRuinFallEye= -RTSRuinFallFacing=).
# FILM=60: a film with 60 pictures a second, WIDTH=1920 HEIGHT=1080.
# SOUND=1: the sounds are worked out but nothing is heard (sound_check.py reads the log).
# EXEC="log LogProjectileWallPass Verbose": more console commands at the start, split by commas.
# Runs inside:  python run_locked.py gpu ruins-fall --wait 60 -- sh run_show.sh ...
export MSYS_NO_PATHCONV=1
sh /d/UE5Projects/RTS_Survival/Source/Tools/ParisMap/ruinfall/import_first.sh
R=D:/UE5Projects/RTS_Survival; TAG=$1; HOUSE=$2; shift 2
MAP=${SHOW_MAP:-/Game/RTS_Survival/Maps/COOP/Coop_Paris}
OUT=$R/Saved/Paris/ruins2/fall/show/$TAG; mkdir -p $OUT; rm -f "${OUT:?}"/*.png
SET=$OUT/settings.ini
printf "[/Script/RTS_Survival.RTSGameUserSettings]\nM_PlayerName=Test\nResolutionSizeX=${WIDTH:-1280}\nResolutionSizeY=${HEIGHT:-720}\n[ScalabilityGroups]\nsg.ResolutionQuality=100\n" > $SET
for q in ViewDistance AntiAliasing Shadow GlobalIllumination Reflection PostProcess Texture Effects Foliage Shading Landscape; do echo "sg.${q}Quality=3" >> $SET; done
STEP="-UseFixedTimeStep -fps=30"; [ -n "$FILM" ] && STEP="-UseFixedTimeStep -fps=$FILM -RTSRuinFallFilm=$FILM -ForceRes"; [ "$CASE" = Cost ] && STEP=   # Cost: real speed
CAT=   # the project setting decides, as for a player
[ -n "$NOFALL" ] && CAT=-RTSRuinFallCatalog=none
AUDIO=-nosound; [ -n "$SOUND" ] && { AUDIO=-deterministicaudio; EXEC="log LogAudio VeryVerbose,log LogAudioConcurrency VeryVerbose${EXEC:+,$EXEC}"; }
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe" $R/RTS_Survival.uproject $MAP -game -windowed -ResX=${WIDTH:-1280} -ResY=${HEIGHT:-720} \
 -RTSRuinFall=${CASE:-Show} -RTSRuinFallHouse=$HOUSE -RTSRuinFallTag=$TAG $CAT "$@" $STEP -unattended -nosplash $AUDIO -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate \
 -ExecCmds="scalability 3,log LogRuinFall Verbose${EXEC:+,$EXEC}" "-GameUserSettingsINI=$SET" -abslog=$OUT/game.log > /dev/null 2>&1 &
PID=$!; W=0
while kill -0 $PID 2>/dev/null; do sleep 3; W=$((W+3)); if [ $W -ge ${LIMIT:-600} ]; then echo timeout; taskkill //F //PID $(cat /proc/$PID/winpid) 2>/dev/null; break; fi; done
echo "materials that failed: $(grep -c "Failed to compile Material" $OUT/game.log)"; grep -E "RTS_RUINFALL|LogRuinFall: |Fatal error|Assertion failed" $OUT/game.log | cut -c1-240 | tail -25; ls $OUT | grep -c png
