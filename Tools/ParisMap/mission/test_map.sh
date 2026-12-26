#!/bin/bash
# Makes UT_CoopParis: a commandlet places the actors (an editor without a window crashes on that), then an editor builds the
# navigation (a commandlet cannot). usage: test_map.sh
export MSYS_NO_PATHCONV=1 PARIS_CHANNEL=paris-mission
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/ParisMap; C=$R/Saved/Paris/cmd/paris-mission; L=$R/Saved/Paris/mission/logs/cmd_testmap_nav.log
bash $T/mission/mission_cmd.sh testmap -run=pythonscript -script=$T/mission/make_test_map.py | grep -v " at " | cut -c1-260
mkdir -p "$C"; rm -f "$C"/req_*.py "$C"/res_*.txt "$C"/tmp_* "$C/server_ready.txt"
python $T/run_locked.py ue paris-mission --wait 30 -- \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe" $R/RTS_Survival.uproject \
  "-ExecCmds=py $T/paris_editor_server.py" "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" \
  -unattended -nosplash -nullrhi -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$L > /dev/null 2>&1 &
LOCK=$!
until [ -f "$C/server_ready.txt" ]; do kill -0 $LOCK 2>/dev/null || { echo "the editor ended early, see $L"; exit 1; }; sleep 2; done
python $T/paris_cmd.py $T/mission/test_map_nav.py --timeout 900
python $T/paris_cmd.py -c "unreal.SystemLibrary.quit_editor()" --timeout 60 > /dev/null
for i in $(seq 40); do kill -0 $LOCK 2>/dev/null || break; sleep 3; done
kill -0 $LOCK 2>/dev/null && taskkill /PID $(cat "$C/server_ready.txt") /F
grep -h "PARIS_TESTMAP" $L | grep -v " at " | cut -c1-260
