#!/bin/sh
# run.sh [solo]: do the round 1 spots end on host and guest? See init_unreal.py. Takes one Development place; saves nothing.
export MSYS_NO_PATHCONV=1 PYTHONDONTWRITEBYTECODE=1; R=D:/UE5Projects/RTS_Survival; H=$R/Source/Tools/BerlinMap/soundscape/coop_probe
export UE_PYTHONPATH=$H SND_PROBE_SOLO=0; [ "$1" = solo ] && export SND_PROBE_SOLO=1
exec python $R/Source/Tools/ParisMap/run_locked.py ue pd-sound --wait 60 -- python $H/play.py $1
