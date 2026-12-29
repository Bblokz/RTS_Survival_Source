#!/bin/bash
# Builds the navigation of the flat test map, or with VELBERT_NAV_MAP=Ger_Velbert_Mission of the copy of the real map: an editor does it (a commandlet cannot) and quits. Needs build.sh first.
# Takes no slot itself; job.sh calls it inside one.
source D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/mission/content/unreal_run.sh
may_change_assets || exit 1
export VELBERT_CHANNEL=vel-mission
CMD=V:/RR_Velbert/cmd/$VELBERT_CHANNEL; LOG=V:/RR_Velbert/mission/logs/content_nav.log
mkdir -p $CMD; rm -f $CMD/req_*.py $CMD/res_*.txt $CMD/tmp_* $CMD/server_ready.txt
python $W/mission/limit.py 900 "$EDITOR" $R/RTS_Survival.uproject \
  "-ExecCmds=py $W/velbert_editor_server.py" "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" \
  "${OPTIONS[@]}" "-abslog=$LOG" > /dev/null 2>&1 &
JOB=$!
until [ -f $CMD/server_ready.txt ]; do kill -0 $JOB 2>/dev/null || { echo "the editor ended early, see $LOG"; exit 1; }; sleep 2; done
python $W/velbert_cmd.py $C/flat_nav.py --timeout 600
python $W/velbert_cmd.py -c "unreal.SystemLibrary.quit_editor()" --timeout 60 > /dev/null
wait $JOB        # limit.py ends its own editor if it does not quit
grep -a "VELBERT_CONTENT" $LOG | sed 's/^.*VELBERT_CONTENT/VELBERT_CONTENT/' | cut -c1-300
grep -aq "VELBERT_CONTENT navigation ok" $LOG
