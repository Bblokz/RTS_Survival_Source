#!/usr/bin/env bash
# Everything that needs the graphics card: the paint test on all vehicle parts, then the pictures in rest.txt.
P=D:/UE5Projects/RTS_Survival; W=$P/Saved/SovietVehicleTeamColor; LOCK=$P/Saved/TeamColorDesigns/.render_lock; cd "$(dirname "$0")"
export UE_CMD=UnrealEditor-Win64-DebugGame-Cmd.exe
until mkdir "$LOCK" 2>/dev/null; do sleep 2; done; trap 'rmdir "$LOCK" 2>/dev/null' EXIT
echo "paint starts $(date +%T)"; rm -rf "$W/paint"; python run_ue.py ue_paint_test.py paint --gpu --out=$W/paint | cut -c1-600; echo "paint ends $(date +%T)"
rmdir "$LOCK"; unset UE_CMD; bash run_captures.sh rest; echo "all done $(date +%T)"
