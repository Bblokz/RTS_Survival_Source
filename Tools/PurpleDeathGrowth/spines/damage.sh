#!/bin/bash
# How much spines hurt a normal attack on a nest in Paris. usage: damage.sh "1 2 3" ["1 0"]; then python damage.py. The settings: see damage_inner.sh
# SLOW=1.5 damage.sh "1 2 3" slow
export SLOW
python D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/run_locked.py ue ${OWNER:-pd-spines} --wait 600 --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" -l D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathGrowth/spines/damage_inner.sh "$1" "${2:-1 0}" > /dev/null 2>&1
echo "damage rounds $1 settings ${2:-1 0}: exit $?"
