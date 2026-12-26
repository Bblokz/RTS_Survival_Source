#!/bin/sh
# sh ue.sh <kind ue|gpu> <script.py> <logname>   one python commandlet behind the Paris lock (ue = -nullrhi)
D=D:/UE5Projects/RTS_Survival
RHI="-nullrhi"; [ "$1" = gpu ] && RHI="-RenderOffscreen -AllowCommandletRendering"
python $D/Source/Tools/ParisMap/run_locked.py $1 paris-seine -- D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe $D/RTS_Survival.uproject -run=pythonscript \
  "-script=$2" -unattended -nosplash $RHI -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$D/Saved/Paris/seine/$3.log > /dev/null 2>&1
echo exit $?
grep -E "SEINE|Traceback|LogPython: Error" $D/Saved/Paris/seine/$3.log | sed 's/^\[[^]]*\]\[[^]]*\]//' | head -${4:-80}
