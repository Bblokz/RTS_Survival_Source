#!/bin/sh
# import_first.sh : when Saved/Paris/ruins2/fall/do_import exists (it holds a log name), the job that got a slot first does that import. Otherwise nothing,
# but it waits for an import that another job of mine has going.
F=/d/UE5Projects/RTS_Survival/Saved/Paris/ruins2/fall
if mv $F/do_import $F/importing 2>/dev/null; then
  sh /d/UE5Projects/RTS_Survival/Source/Tools/ParisMap/ruinfall/ruinfall_cmd.sh ruin_fall_build.py $(cat $F/importing) -nullrhi PIECES=${PIECES:-P2,F3,B1} | cut -c1-900
  rm -f $F/importing
fi
W=0; while [ -f $F/importing ] && [ $W -lt 400 ]; do sleep 5; W=$((W+5)); done
