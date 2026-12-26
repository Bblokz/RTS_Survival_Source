#!/bin/sh
# Textures and materials, houses and heaps, street pieces: one slot. sh build_all.sh  (through run_locked.py ue tenements --debuggame)
H=$(dirname "$0")
for s in war_material_build:material war_kit_build:kit war_death_build:death_check war_street_build:street war_verify:verify; do
  sh "$H/ten_cmd.sh" ${s%%:*}.py ${s##*:} -nullrhi | grep -E "WAR_TEN (MATERIAL|KIT|STREET|DEATH|VERIFY)|exit|Error" | tail -4 | cut -c1-900
done
