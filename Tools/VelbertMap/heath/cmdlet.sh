#!/bin/sh
# sh cmdlet.sh <script.py> <logname> [wait minutes]: one python commandlet (DebugGame, no graphics) behind the machine queue
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/VelbertMap; L=V:/RR_Velbert/heath/logs; LOG=$L/$2.log
E=UnrealEditor-Win64-DebugGame-Cmd.exe; D=--debuggame; [ -n "$DEV" ] && { E=UnrealEditor-Cmd.exe; D=; }          # DEV=1: Development, for when the DebugGame queue is long
# the owner may keep us out of the assets: wait
while powershell -NoProfile -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | grep -q HANDS_OFF; do sleep 60; done
# an open map holds my files (error 32)
case $1 in ue_verify*.py|ue_walls.py|heath6_ue.py|heath7_ue.py|heath8_ue.py|prove6.py|prove7.py|prove8.py) true;; *) false;; esac || python -B $T/heath/held.py 40 || { echo 'assets held, not run'; exit 1; }
python $T/run_locked.py ue vel-heath --wait ${3:-120} $D -- D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$E $R/RTS_Survival.uproject -run=pythonscript "-script=$T/heath/$1" -unattended -nosplash -nullrhi -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > $L/$2_lock.log 2>&1
echo "exit $?"
tail -3 $L/$2_lock.log
grep -a -E "HEATH|EXP |Traceback|LogPython: Error|Error: |Error saving" $LOG | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-400 | head -${4:-120}
