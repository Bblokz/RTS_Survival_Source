#!/bin/bash
# Quits only the background editor started by map/editor.ps1.
P=$(tr -d '\r\n ' < /d/UE5Projects/RTS_Survival/Saved/Multiplayer/codex/berlin/editor.pid)
python /d/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/berlin_cmd.py -c "unreal.SystemLibrary.quit_editor()"
for i in $(seq 1 45); do tasklist //FI "PID eq $P" | grep -q $P || { echo "editor closed"; exit 0; }; sleep 2; done; echo "editor still open"
