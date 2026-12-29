#!/bin/bash
# ring_pictures.sh <folder below V:/RR_Velbert/mission/ring>   One game with pictures of the howitzers' target ring, from the camera of the player:
# on a lit lie, on a dark one with tanks in it, on open ground, across the rim of hill 1 and across ramp r1; each at the start and near the end of its clock.
source D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/mission/content/unreal_run.sh
[ -z "$1" ] && { echo "needs a folder name"; exit 2; }
OUT=V:/RR_Velbert/mission/ring/$1; mkdir -p "$OUT"
SHOTS=$R/Saved/Velbert/shots
rm -f "$SHOTS"/ring_*.png
MAP=${MAP:-/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert}
# Off: the fog of war. It paints ground black that the player does not see, and the ring with it (pictures r1).
VIEW="Exec py V:/RR_Velbert/mission/ring/ring_view.py;Look ring_view"
# In a window without a person the mouse lies at its edge and pushes the camera south, so the camera goes back right before every picture.
# Units stand at every place, else the fog hides the ground.
shot() { SCRIPT+=";Look $1;Wait 0.8;Shot $2"; }
SCRIPT="Exec scalability 3;Force 90;Cut;Spawn lie_1 Tank_PzIV_G*3;Force 30;Wait 3"
SCRIPT+=";Aim Lie1;Wait 1"; shot lie_1 ring_lit_start; SCRIPT+=";Wait 20"; shot lie_1 ring_lit_end; SCRIPT+=";Wait 14"
SCRIPT+=";Lie 1 Off;Disband;Spawn lie_1 Tank_PzIV_G*3;Force 30;Wait 6;Aim Lie1;Wait 1"; shot lie_1 ring_dark_start; SCRIPT+=";Wait 20"; shot lie_1 ring_dark_end; SCRIPT+=";Wait 14"
SCRIPT+=";Disband;Spawn opening_lamp Tank_PzIV_G*2;Force 30;Wait 3;Film Opening;Wait 6.5;Cut;Wait 0.3"; shot opening_lamp ring_rim_start; SCRIPT+=";Wait 3"; shot opening_lamp ring_rim_end; SCRIPT+=";Wait 6"
SCRIPT+=";Exec py V:/RR_Velbert/mission/ring/move_lamp.py;Wait 1;Disband;Spawn opening_lamp Tank_PzIV_G*2;Force 30;Wait 3;Film Opening;Wait 6.5;Cut;Wait 0.3"; shot opening_lamp ring_ramp_start; SCRIPT+=";Wait 3"; shot opening_lamp ring_ramp_end; SCRIPT+=";Wait 6"
# Last, because these shells free the Purple Death and its film comes 38 s after the aim.
SCRIPT+=";Disband;Spawn basket_1 Tank_PzIV_G*2;Force 30;Wait 3;Aim Basket1;Wait 1"; shot basket_1 ring_open_start; SCRIPT+=";Wait 20"; shot basket_1 ring_open_end; SCRIPT+=";Wait 1;Quit"
python $W/run_locked.py gpu vel-mission --wait 180 ${DBG:+--debuggame} -- python $W/mission/limit.py 600 "$EDITOR" $R/RTS_Survival.uproject $MAP \
  -game -windowed -ResX=1600 -ResY=900 -unattended -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate \
  -VelbertStart=Lie1Salvo "-VelbertScript=$SCRIPT" -abslog=$OUT/game.log > $OUT/game.out 2>&1
echo "exit $?"
grep -a "RTS_VELBERT ring\|RTS_VELBERT script\|Fatal error\|Assertion failed\|ring for the shells" $OUT/game.log | cut -c1-260 | tail -60
mv "$SHOTS"/ring_*.png "$OUT"/ 2>/dev/null; ls "$OUT"
