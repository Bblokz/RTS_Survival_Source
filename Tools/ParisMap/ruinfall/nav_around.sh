#!/bin/bash
# Runs nav_around.py in a throwaway editor without drawing. Nothing is saved.
export MSYS_NO_PATHCONV=1 PARIS_CHANNEL=ruins-fall
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/ParisMap; C=$R/Saved/Paris/cmd/ruins-fall; L=$R/Saved/Paris/ruins2/fall/logs/nav_around.log
mkdir -p "$C"; rm -f "$C"/req_*.py "$C"/res_*.txt "$C"/tmp_* "$C/server_ready.txt"
python $T/run_locked.py ue ruins-fall --wait 60 -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe" $R/RTS_Survival.uproject \
  "-ExecCmds=py $T/paris_editor_server.py" "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" \
  -unattended -nosplash -nullrhi -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$L > /dev/null 2>&1 &
LOCK=$!
until [ -f "$C/server_ready.txt" ]; do kill -0 $LOCK 2>/dev/null || { echo "the editor ended early, see $L"; exit 1; }; sleep 2; done
python $T/paris_cmd.py $R/Saved/Paris/mission/nav_ledge_load.py --timeout 400 | tail -3 | cut -c1-300
python $T/paris_cmd.py $T/ruinfall/nav_around.py --timeout 500 | tail -3 | cut -c1-400
python $T/paris_cmd.py -c "unreal.SystemLibrary.quit_editor()" --timeout 60 > /dev/null
for i in $(seq 30); do kill -0 $LOCK 2>/dev/null || break; sleep 3; done
kill -0 $LOCK 2>/dev/null && taskkill /PID $(cat "$C/server_ready.txt") /F
grep -ah "RUINFALL" $L | sed 's/^.*RUINFALL/RUINFALL/' | cut -c1-1000
