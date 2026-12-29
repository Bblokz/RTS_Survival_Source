#!/bin/bash
# ue.sh <build|ue|gpu> <command...> : runs a command of this fleet while holding its place in the shared queue of the PC.
K=$1; shift; cd /d/UE5Projects/RTS_Survival; exec python Source/Tools/ParisMap/run_locked.py $K towfleet --debuggame --wait 240 -- "$(cygpath -am "$BASH")" "$@"
