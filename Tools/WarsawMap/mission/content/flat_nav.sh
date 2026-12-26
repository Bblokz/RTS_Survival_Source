#!/bin/bash
# Builds the navigation of the flat test map, or with WARSAW_NAV_MAP=Ger_Warschau_Mission of the copy of the real map: an editor does it (a commandlet cannot) and quits. Needs build.sh first.
# Takes no slot itself; job.sh calls it inside one.
source D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/mission/content/unreal_run.sh
may_change_assets || exit 1
export WARSAW_CHANNEL=warsaw-mission
CMD=$R/Saved/Warsaw/cmd/$WARSAW_CHANNEL; LOG=$R/Saved/Warsaw/mission/logs/content_nav.log
mkdir -p $CMD; rm -f $CMD/req_*.py $CMD/res_*.txt $CMD/tmp_* $CMD/server_ready.txt
python $W/mission/limit.py 900 "$BIN/UnrealEditor.exe" $R/RTS_Survival.uproject \
  "-ExecCmds=py $W/warsaw_editor_server.py" "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" \
  "${OPTIONS[@]}" "-abslog=$LOG" > /dev/null 2>&1 &
JOB=$!
until [ -f $CMD/server_ready.txt ]; do kill -0 $JOB 2>/dev/null || { echo "the editor ended early, see $LOG"; exit 1; }; sleep 2; done
python $W/warsaw_cmd.py $C/flat_nav.py --timeout 600
python $W/warsaw_cmd.py -c "unreal.SystemLibrary.quit_editor()" --timeout 60 > /dev/null
wait $JOB        # limit.py ends its own editor if it does not quit
grep -a "WARSAW_CONTENT" $LOG | sed 's/^.*WARSAW_CONTENT/WARSAW_CONTENT/' | cut -c1-300
grep -aq "WARSAW_CONTENT navigation ok" $LOG
