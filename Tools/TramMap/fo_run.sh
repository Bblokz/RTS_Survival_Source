#!/usr/bin/env bash
# Run one TramMap editor script in a throwaway offscreen editor (own DDC, own log). Usage:
#   FO_SHOT_TAG=r1 bash Source/Tools/TramMap/fo_run.sh fo_shots.py [log name]
# FO_NULLRHI=1 runs without the GPU (apply, verify, probe): no wait for GPU memory; shots need the GPU.
# Refuses to start while GPU memory is above FO_GPU_MAX_MIB (default 7000): other headless runs share the card.
set -u
ROOT=/d/UE5Projects/RTS_Survival
SCRIPT=$1
LOG=${2:-$(basename "$SCRIPT" .py)}
ENGINE=/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe
mkdir -p $ROOT/Saved/TramMap/logs
RENDER="-RenderOffscreen"
[ -n "${FO_NULLRHI:-}" ] && RENDER="-nullrhi"
for i in $(seq 1 360); do
  [ -n "${FO_NULLRHI:-}" ] && break
  used=$(nvidia-smi --query-gpu=memory.used --format=csv,noheader,nounits | tr -d ' \r')
  [ "$used" -lt "${FO_GPU_MAX_MIB:-7000}" ] && break
  [ "$i" = 1 ] && echo "waiting for GPU (${used} MiB used)"
  sleep 10
done
"$ENGINE" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" /Engine/Maps/Entry -unattended -nop4 $RENDER \
  -NoShaderWorkerDebugInfo -nosound -ddc=NoZenLocalFallback \
  -LocalDataCachePath=D:/UE5Projects/RTS_Survival/Saved/TramMap/DDC -NoSplash -NoSourceControl \
  -abslog=D:/UE5Projects/RTS_Survival/Saved/TramMap/logs/$LOG.log \
  "-ExecutePythonScript=D:/UE5Projects/RTS_Survival/Source/Tools/TramMap/$SCRIPT"
echo "exit $?"
grep -E "FO_|TRAM|Traceback|Error: |LogPython: Error" $ROOT/Saved/TramMap/logs/$LOG.log | grep -v -E "EOSSDK|LogPackFactory|alertSolid|Icon128" | tail -40
