#!/bin/bash
# third pass, once the DebugGame editor holds AVelbertMill and AVelbertEvacuation: their Blueprints, then the logic test. Argument: the output file of the shared build
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/workshop
DLL=D:/UE5Projects/RTS_Survival/Binaries/Win64/UnrealEditor-RTS_Survival-Win64-DebugGame.dll
has() { python -c "import sys;b=open('$DLL','rb').read();sys.exit(0 if 'has no vehicle component'.encode('utf-16-le') in b else 1)" 2>/dev/null; }
until has; do sleep 20; done
echo "classes are in the DebugGame editor"; sleep 20
bash ue.sh build_bp workshop_build.py WS_STEPS=mills,evacuation
grep -aq "RESULT OK" V:/RR_Velbert/workshop/logs/build_bp.log || { echo "Blueprints failed, no test"; exit 1; }
bash ed.sh workshop_test.py test
