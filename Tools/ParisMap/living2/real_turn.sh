#!/bin/bash
# real_turn.sh   one graphics slot, about 15 minutes: the 12 views of the REAL Coop_Paris (only read) at normal and at the lowest settings, then the bird test.
# Per view: _var1 and _var2 = two frames 2 s apart, _var3 = with the fog of war, _var4 = the engine's own panel with the render size.
R=D:/UE5Projects/RTS_Survival; S=$R/Source/Tools/ParisMap/living2; MAP=/Game/RTS_Survival/Maps/COOP/Coop_Paris
grep -q "^RESULT: saved and checked, no faults" $R/Saved/Paris/living2/logs/real_all.txt || { echo "STOP: the placement is not checked, slot given back"; exit 8; }
date +"start %H:%M:%S"
bash $S/game_shots.sh real_12 $MAP 12
date +"normal done %H:%M:%S"
CHECKED=1 LOW=1 bash $S/game_shots.sh real_low $MAP 12
date +"lowest done %H:%M:%S"
MSYS_NO_PATHCONV=1 bash $S/birdtest.sh
date +"birds done %H:%M:%S"
