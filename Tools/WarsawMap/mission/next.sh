#!/bin/bash
# usage: next.sh <job.sh step> [step...]   Builds the Development game first (shared with all agents) and runs the job only when that worked.
cd /d/UE5Projects/RTS_Survival; L=Saved/Warsaw/mission/logs
python Source/Tools/WarsawMap/shared_build.py dev warsaw-mission --wait 240 > $L/shared_call.txt 2>&1
CODE=$?
[ $CODE = 0 ] || { grep -aE "error C|error LNK|fatal error" Saved/Warsaw/main/logs/shared_dev.log | sort -u | head -8 | cut -c1-300; echo "build failed, code $CODE"; echo "job done"; exit 1; }
echo "build ok $(date +%T)"
bash Source/Tools/WarsawMap/mission/job.sh "$@"
echo "job done"
