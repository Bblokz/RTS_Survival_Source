#!/bin/bash
# Runs an editor commandlet or automation filter. usage: cmdlet.sh <tag> <args...>
cd /d/UE5Projects/RTS_Survival; T=$1; shift; L=Saved/Multiplayer/codex/berlin/cmd_$T.log
/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe "D:\\UE5Projects\\RTS_Survival\\RTS_Survival.uproject" "$@" -unattended -nullrhi -nop4 -nosplash -nosound -DisablePlugins=Fab,BpGeneratorUltimate -abslog="$(cygpath -w $PWD/$L)" > /dev/null 2>&1
echo "$T exit $?"
