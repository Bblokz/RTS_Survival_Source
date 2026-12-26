#!/bin/bash
# The wheat: materials, tufts and the two field Blueprints alone, then the tests. Waits for the files OUTSIDE the editor; if they are taken meanwhile, the editor closes and we
# wait again. usage: import_wheat.sh <tag>
D=D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death; L=D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/logs/assets_$1.log
NAMES="M_WAR_DEA_Wheat MI_WAR_DEA_Wheat M_WAR_DEA_PlotSoil SM_WAR_DEA_WheatTuft_A SM_WAR_DEA_WheatTuft_B SM_WAR_DEA_WheatTuft_C SM_WAR_DEA_WheatTrampled"
BP="BP_WAR_DEA_TrialWheat BP_WAR_DEA_TestBed BP_DEA_WheatLite BP_DEA_WheatRound5"
for n in 1 2 3 4 5 6; do
  python $D/wait_free.py 180 $NAMES $BP || exit 1
  powershell -NoProfile -File D:/UE5Projects/RTS_Survival/Source/Tools/AgentEditor/status.ps1 | grep -q "HANDS_OFF\|PLAYTESTING" && { echo OWNER_BUSY; exit 1; }
  rm -f $L
  DEA_AGAIN=${NAMES// /,} DEA_ONLY=${BP// /,} DEA_STEPS=materials,meshes,blueprints sh $D/run_assets.sh $D/build_assets.py assets_$1 | grep "WARDEA\|exit\|error X" | cut -c1-300
  grep -q "WARDEA DONE fails=0" $L && ! grep -q "Error saving" $L && break
  grep -q "files in use, nothing changed" $L || { echo ASSETS_FAILED; exit 1; }
done
{ grep -q "WARDEA DONE fails=0" $L && ! grep -q "Error saving" $L; } || { echo STILL_IN_USE; exit 1; }
bash $D/tests.sh $1 RTS.WarsawDeath
