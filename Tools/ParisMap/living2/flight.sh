#!/bin/bash
# flight.sh <map package>   flight.py inside the running game: which of our loops start and stop on a camera flight. Silent on the speakers.
# Offscreen with the graphics card, because with -nullrhi the ear stays at the world origin. Through the lock tool:
#   python ../run_locked.py gpu paris-living2 --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" flight.sh <map>
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; LOG=$R/Saved/Paris/living2/logs/flight.log; rm -f "$LOG"
. D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2/own_settings.sh flight 0; shared_state before
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" $R/RTS_Survival.uproject "/Game/${1#*/Game/}" -game -unattended -nosplash -RenderOffscreen -windowed -ResX=960 -ResY=540 \
  -deterministicaudio "$GUS" -NoLoadingScreen -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate "-ExecCmds=t.MaxFPS 30, scalability 0, py $R/Source/Tools/ParisMap/living2/flight.py" -abslog=$LOG > /dev/null 2>&1 &
GAME=$!                                    # the sounds run, but into the non-realtime renderer: the speakers must stay silent
while kill -0 $GAME 2>/dev/null; do
  if grep -q "Using Audio Hardware Device" "$LOG" 2>/dev/null && ! grep -q "Using Audio Hardware Device Non-realtime Renderer" "$LOG"; then kill $GAME; echo "STOP: a real sound device was opened, my game was ended"; break; fi
  sleep 1; done
wait $GAME; echo "exit $?"; shared_state after; echo "sound device: $(grep -o "Using Audio Hardware Device.*\|platform API: .*" "$LOG" | tr '\n' ' ')"; grep -E "PARLIV2|LogPython: Error|LogAudio.*(Error|Warning)" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-600
