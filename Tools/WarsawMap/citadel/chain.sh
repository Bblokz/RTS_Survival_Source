#!/bin/sh
# usage: [CIT_STEPS=meshes] chain.sh <n> [pics]   status check, import, headless test, pictures; stops at the first thing that is not good
cd /d/UE5Projects/RTS_Survival || exit 1
SH="C:/Program Files/Git/bin/sh.exe"; LOCK=Source/Tools/WarsawMap/run_locked.py; C=Source/Tools/WarsawMap/citadel; L=Saved/Warsaw/citadel/logs
for try in 1 2 3 4 5; do
  python $C/free.py || { echo "CHAIN stop: files held"; exit 5; }
  S=$(powershell -NoProfile -File Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r'); echo "status $S"
  [ "$S" = AWAY ] || { echo "CHAIN stop: owner status $S"; exit 2; }
  python $LOCK ue citadel --debuggame -- "$SH" $C/ue.sh import$1 CIT_EDITOR=dbg CIT_STEPS=${CIT_STEPS:-blueprints}; echo "import $try lock exit $?"
  grep -q "CITADEL RESULT HELD" $L/import$1.log || break
done
grep -q "CITADEL RESULT OK" $L/import$1.log || { echo "CHAIN stop: import not good"; exit 3; }
grep -q "Error saving" $L/import$1.log && { echo "CHAIN stop: Error saving"; exit 3; }
python $LOCK ue citadel --debuggame -- "$SH" $C/cit_test.sh test$1; echo "test lock exit $?"
grep -q "CITTEST.*RESULT OK" $L/test$1.log || { echo "CHAIN stop: test not good"; exit 4; }
[ "$2" = pics ] || exit 0
python $LOCK gpu citadel --debuggame --wait 200 -- "$SH" $C/cit_test.sh pics$1 CIT_PICS=1 CIT_MAP=/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau; echo "pictures lock exit $?"
