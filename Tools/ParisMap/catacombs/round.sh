#!/bin/bash
# import, Blueprints, pictures; stops at the first failure
cd /d/UE5Projects/RTS_Survival; S=Source/Tools/ParisMap/catacombs; D=D:/UE5Projects/RTS_Survival/$S; L=Saved/Paris/catacombs/logs
step() {   # tries again when another editor held a file during the save
  for n in 1 2 3 4 5; do python $S/wait_free.py 60 || return 1; "$@" | grep "RESULT .* OK" && return 0; done; return 1
}
export EXE=UnrealEditor-Win64-DebugGame-Cmd.exe; step bash $S/run_cmdlet.sh ue_import.py import render || exit 1
export EXE=UnrealEditor-Cmd.exe; step bash $S/run_cmdlet.sh ue_blueprints.py blueprints || exit 1
bash $S/run_editor.sh gpu 580 $D/req_open.py "import cata_shots; _defer = cata_shots.start('warm', ['station_arc'], warm=900)" "import cata_shots; _defer = cata_shots.start('sealed')" \
 "import cata_shots; _defer = cata_shots.start('burst', None, True, False)" > $L/gpu_run.txt 2>&1
tail -4 $L/gpu_run.txt
