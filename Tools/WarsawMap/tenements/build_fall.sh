#!/bin/sh
# The 50 houses and their colours, the check, then the squad and falling tests without graphics: one slot.
#   KIT_STEPS=meshes,heaps,base,ruins,table (with KIT_ONLY=Remnants for the meshes alone) after a change of the models
#   python ../run_locked.py ue tenements --debuggame -- sh build_fall.sh
H=$(dirname "$0")
python "$H/wait_free.py" 5 || { echo "house files are held, not built"; exit 1; }
KIT_STEPS=${KIT_STEPS:-ruins,table} sh "$H/ten_cmd.sh" war_kit_build.py kit -nullrhi | grep -E "WAR_TEN KIT|exit|Error" | tail -4 | cut -c1-900
TEN_CHECK=1 sh "$H/ten_cmd.sh" war_death_build.py death_check -nullrhi | grep -E "WAR_TEN DEATH|exit|Error" | tail -4 | cut -c1-900
sh "$H/ten_test_null.sh" ${TESTS:-squads} 420 12
