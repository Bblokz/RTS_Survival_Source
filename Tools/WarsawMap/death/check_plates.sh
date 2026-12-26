#!/bin/bash
# Shared build, tests, then three runs on the Warsaw map without graphics: cover over 24 places, a tank and squad across the plates, five flame squads.
D=/d/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death; O=/d/UE5Projects/RTS_Survival/Saved/Warsaw/death/runs
[ "$1" = runs ] || bash $D/build_test.sh plates || exit 1
export MAP=/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau
python -c "import json,sys;sys.exit(json.load(open('D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/logs/report_plates/index.json',encoding='utf-8-sig'))['failed'])" || { echo TESTS_FAILED; exit 1; }
for n in ground cross_plates factor2; do bash $D/play_script.sh $D/scripts/$n.txt $n null | grep "DONE\|exit\|Fatal"; done
grep -h "WAR_GROUND at\|WAR_THICK" $O/ground.log | sed 's/.*Display: //' | cut -c1-330
python D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death/drawn_report.py factor2
