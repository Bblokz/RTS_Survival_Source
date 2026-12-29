#!/bin/bash
# after_live.sh load|gpu   proof after look_live.sh. Saves nothing in Content.
#   load: python ../run_locked.py ue  ruins-look --debuggame -- <bash.exe> .../after_live.sh load     fresh load of the kit, stretch of the live meshes
#   gpu:  python ../run_locked.py gpu ruins-look --debuggame -- <bash.exe> .../after_live.sh gpu      shell holes, death, pictures of the running game (views.txt of pics/live)
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/ParisMap; W=$R/Saved/Paris/ruins2/look
if [ "$1" = load ]; then
  export LIMIT=600
  sh $T/ruinlook/ruinlook_cmd.sh ../haussmann/haussmann_verify.py live_verify -nullrhi; grep -a "PARIS_HAUS\|VERIFY" $W/logs/live_verify.log | cut -c1-400 | tail -8
  sh $T/ruinlook/ruinlook_cmd.sh uv_dump.py live_uv -nullrhi UV_TAG=after
else
  for t in holes death; do sh $T/haussmann/haussmann_test.sh $t 500; grep -a "PARIS_HAUS\|TEST\|FAILED" $R/Saved/Paris/haussmann/test/$t.log | cut -c1-260 | tail -14; done
  bash $W/pics/live/job.sh
fi
