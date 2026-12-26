#!/bin/bash
# Writes the fire factor into our data asset once no game holds the file. usage: set_factor.sh <factor>
D=D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death; L=D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/logs/set_factor.log
for n in 1 2 3 4 5 6; do
  python $D/wait_free.py 180 DA_WAR_PurpleDeath || exit 1
  powershell -NoProfile -File D:/UE5Projects/RTS_Survival/Source/Tools/AgentEditor/status.ps1 | grep -q "HANDS_OFF\|PLAYTESTING" && { echo OWNER_BUSY; exit 1; }
  rm -f $L
  DEA_FACTOR=$1 sh $D/run_assets.sh $D/set_factor.py set_factor | grep "WARDEA\|exit\|Error"
  grep -q "WARDEA DONE fails=0" $L && ! grep -q "Error saving" $L && { ls -l --time-style=+%T $D/../../../../Content/RTS_Survival/Blueprints/Environment/Warsaw/Death/DA_WAR_PurpleDeath.uasset; echo SAVED; exit 0; }
done
echo NOT_SAVED; exit 1
