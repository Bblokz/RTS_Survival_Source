#!/bin/bash
[ -f D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/PAUSE ] && { echo PAUSED; exit 1; }                # remove that file to go on
# usage: tests.sh <tag> <filter+filter>. Headless automation run in one ue slot; prints result counts and failures.
cd /d/UE5Projects/RTS_Survival
R=D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/logs
rm -rf $R/report_$1
python Source/Tools/WarsawMap/run_locked.py ue death --wait 90 -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject -unattended -nullrhi -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate "-ExecCmds=Automation RunTests $2" "-TestExit=Automation Test Queue Empty" -ReportExportPath=$R/report_$1 -abslog=$R/tests_$1.log > $R/tests_$1.out 2>&1
echo "exit $?"
python - "$R/report_$1/index.json" <<'PY'
import json,sys
d=json.load(open(sys.argv[1],encoding='utf-8-sig'))
print('ok',d['succeeded'],'warn',d.get('succeededWithWarnings'),'failed',d['failed'],'notrun',d['notRun'])
for t in d['tests']:
    if t['state'] not in('Success',):
        print(t['state'],t['fullTestPath'])
        for e in t.get('entries',[])[:4]:
            if e['event']['type']=='Error': print('   ',e['event']['message'][:300])
PY
