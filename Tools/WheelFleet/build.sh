#!/bin/bash
# build.sh [Gear] : makes the sprung-wheel assets and the trial Blueprint (DebugGame editor, no graphics card).
cd D:/UE5Projects/RTS_Survival; export WHEEL_GEAR=${1:-Puma}; S=D:/UE5Projects/RTS_Survival/Source/Tools/WheelFleet
powershell -NoProfile -File Source/Tools/AgentEditor/status.ps1 | head -1 | grep -q AWAY || { echo 'the owner is there, not now'; exit 75; }
for s in build_wheels make_trial_blueprint; do bash Source/Tools/RunningGear/run_py.sh DebugGame $S/$s.py wheel_$s.log; done
