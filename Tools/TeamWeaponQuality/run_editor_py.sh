#!/usr/bin/env bash
# Runs one editor Python script from this folder in a throwaway offscreen Development editor (own log).
# Usage: bash Source/Tools/TeamWeaponQuality/run_editor_py.sh audit_fire_legs.py [log name]
ROOT=/d/UE5Projects/RTS_Survival
SCRIPT=$1; LOG=${2:-$(basename "$SCRIPT" .py)}
ENGINE=/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe
mkdir -p $ROOT/Saved/TWFireLegs/logs
MSYS_NO_PATHCONV=1 "$ENGINE" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" -unattended -nop4 -RenderOffscreen \
  -nosound -NoSplash -NoSourceControl -abslog=D:/UE5Projects/RTS_Survival/Saved/TWFireLegs/logs/$LOG.log \
  "-ExecutePythonScript=D:/UE5Projects/RTS_Survival/Source/Tools/TeamWeaponQuality/$SCRIPT"
echo "exit $?"
grep -E "TWFL|Traceback|LogPython: Error" $ROOT/Saved/TWFireLegs/logs/$LOG.log | tail -60
