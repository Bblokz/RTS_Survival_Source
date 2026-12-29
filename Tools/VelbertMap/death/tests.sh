#!/bin/bash
# usage: tests.sh <tag> <filter+filter>. Headless automation run in one ue slot; prints result counts, failures and the measured numbers.
# GPU=1: with a real renderer in the gpu lane; only there the growth has tiles, so the skin tests look at what is drawn.
[ "$1" = b8gpu ] && { echo "ran inside the one graphics job"; exit 0; }
cd /d/UE5Projects/RTS_Survival
R=V:/RR_Velbert/death/runs
SLOT=ue; DRAW="-nullrhi"; if [ -n "$GPU" ]; then SLOT=gpu; DRAW="-RenderOffscreen"; fi
python Source/Tools/VelbertMap/run_locked.py $SLOT vel-death --wait 240 -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -unattended $DRAW -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate "-ExecCmds=Automation RunTests $2" "-TestExit=Automation Test Queue Empty" -ReportExportPath=$R/report_$1 -abslog=V:/RR_Velbert/death/logs/tests_$1.log > $R/tests_$1.out 2>&1
echo "exit $?"
python - "$R/report_$1/index.json" <<'PY'
import json,sys
d=json.load(open(sys.argv[1],encoding='utf-8-sig'))
print('ok',d['succeeded'],'warn',d.get('succeededWithWarnings'),'failed',d['failed'],'notrun',d['notRun'])
for t in d['tests']:
    print(t['state'],t['fullTestPath'])
    for e in t.get('entries',[])[:12]:
        print('   ',e['event']['type'],e['event']['message'][:260])
PY
