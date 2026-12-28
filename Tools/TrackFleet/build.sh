#!/bin/bash
# build.sh <Gear> [Gear...] : checks the gears and puts their links into the chassis meshes (headless, waits for a free Unreal slot).
cd D:/UE5Projects/RTS_Survival/Source/Tools/TrackFleet
for g in "$@"; do python check_gear.py $g > /dev/null || { echo "$g fails its check"; exit 1; }; done
powershell -NoProfile -File ../AgentEditor/status.ps1 | head -1
cd ../../..; export TRACK_GEARS="$*"; LOG=Saved/TrackFleet/logs/build_$1.log
python Source/Tools/ParisMap/run_locked.py ue running-gear --wait 60 -- "C:/Program Files/Git/bin/bash.exe" Source/Tools/TrackFleet/run_editor_py.sh \
  D:/UE5Projects/RTS_Survival/Source/Tools/TrackFleet/build_gear.py D:/UE5Projects/RTS_Survival/$LOG
grep -E "ZZ" $LOG | sed 's/.*ZZ//' | grep -E "BUILT|FAILED|CHANGED|body|level 0" | cut -c1-230
