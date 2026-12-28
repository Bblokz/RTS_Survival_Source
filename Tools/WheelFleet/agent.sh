#!/bin/bash
# agent.sh <task folder under Saved/WheelFleet/codex> [brief] : one Codex agent (gpt-6.2-sol, high) with the brief in that folder.
R=D:/UE5Projects/RTS_Survival; D=$R/Saved/WheelFleet/codex/$1; cd $R
timeout ${LIMIT:-5400} codex exec -C $R -m gpt-6.2-sol -c model_reasoning_effort=high -s workspace-write -o $D/handback.md - < $D/${2:-brief.md} > $D/run.log 2>&1
echo "$1 exit $?"; tail -c 200 $D/run.log | tail -2
