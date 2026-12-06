#!/bin/sh
# Applies pass_through_setup.py in a DebugGame commandlet (needs the DebugGame DLL with RTS.WallHoles.SetShellPassThrough).
export MSYS_NO_PATHCONV=1
OUTDIR=D:/UE5Projects/RTS_Survival/Saved/WallChunks/PassThrough
mkdir -p $OUTDIR
LOG=$OUTDIR/setup.log
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -run=pythonscript -script="D:/UE5Projects/RTS_Survival/Source/Tools/WallChunks/PassThrough/pass_through_setup.py" -unattended -nosplash -NoSound -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit=$?"
grep -E "RTS_WALL_PASS_SETUP (SAVED|FAIL)|Error: |LogPython: Error|Traceback" $LOG | cut -c1-400 | tail -40
