#!/bin/bash
# strip_pictures.sh <folder below V:/RR_Velbert/mission/strip>   One game at 1280x720 (the smallest screen the texts must be readable on):
# the marked road of the column on the third hill and at its foot, as the player sees it at the announcement; then a squad on the road
# at its first clue, in the world and as the mark "Seen by the column" in the tactical map.
source D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/mission/content/unreal_run.sh
[ -z "$1" ] && { echo "needs a folder name"; exit 2; }
OUT=V:/RR_Velbert/mission/strip/$1; mkdir -p "$OUT"
SHOTS=$R/Saved/Velbert/shots
rm -f "$SHOTS"/strip_*.png
MAP=${MAP:-/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert}
# The camera shows the ground south of the point it stands over, so it stands about 33 m further north. Units lift the fog of war.
# In a window without a person the mouse pushes the camera, so it goes back right before every picture.
shot() { SCRIPT+=";Look $1;Wait 0.8;Shot $2;Wait 0.3"; }
SCRIPT="Exec scalability 3;Speed 0;Force 90;Cut;Exec DisableAllScreenMessages;Disband;Spawn 166,308 Tank_PzIV_G*2;Spawn 236,300 Tank_PzIV_G*2;Force 30;Wait 4"
shot 200,318 strip_hill3; shot 270,310 strip_foot
SCRIPT+=";Map;Wait 1.5;Shot strip_map_announced;Map;Disband;Spawn 206,110 Squad_Ger_JagerTruppKar98k;Force 30;Lamp 900;Speed 1;Until clues=1 200"
shot 239,105 strip_seen_world
SCRIPT+=";Map;Wait 1.5;Shot strip_seen_map;Wait 0.5;Quit"
python $W/run_locked.py gpu vel-mission --wait 180 ${DBG:+--debuggame} -- python $W/mission/limit.py 600 "$EDITOR" $R/RTS_Survival.uproject $MAP \
  -game -windowed -ResX=1280 -ResY=720 -unattended -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate \
  -VelbertStart=ColumnSoon "-VelbertScript=$SCRIPT" -abslog=$OUT/game.log > $OUT/game.out 2>&1
echo "exit $?"
grep -a "strip shown\|strip: no\|column_sees\|ClueFound\|RTS_VELBERT script \[\(Shot\|Spawn\|Map\|Until\)\|orders sent\|Fatal error\|Assertion failed" $OUT/game.log | cut -c1-240 | tail -40
mv "$SHOTS"/strip_*.png "$OUT"/ 2>/dev/null; ls "$OUT"
