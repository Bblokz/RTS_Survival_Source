#!/bin/bash
# The new grain heap (mesh, two textures, one instance). No map. Last line SAVED = done. usage: import_heap.sh
D=D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/death; L=D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/logs/assets_heap.log
NAMES="T_WAR_DEA_GrainHeap_N T_WAR_DEA_GrainHeap_M MI_WAR_DEA_GrainHeap SM_WAR_DEA_GrainHeap"
for n in 1 2 3 4 5 6; do
  python $D/wait_free.py 180 $NAMES || exit 1
  powershell -NoProfile -File D:/UE5Projects/RTS_Survival/Source/Tools/AgentEditor/status.ps1 | grep -q "HANDS_OFF\|PLAYTESTING" && { echo OWNER_BUSY; exit 1; }
  rm -f $L
  DEA_AGAIN=${NAMES// /,} DEA_STEPS=textures,materials,meshes sh $D/run_assets.sh $D/build_assets.py assets_heap | grep "WARDEA\|exit\|error X" | cut -c1-300
  grep -q "WARDEA DONE fails=0" $L && ! grep -q "Error saving" $L && { echo SAVED; exit 0; }
  grep -q "files in use, nothing changed" $L || { echo ASSETS_FAILED; exit 1; }
done
echo NOT_SAVED; exit 1
