#!/bin/bash
# infantry_ring_pictures.sh <folder below V:/RR_Velbert/mission/infantry_ring>   One game: an own rifle squad beside an enemy squad on dark heath and on a lit lie,
# each with the ring on, off, and for comparison with the ring of a selected soldier. Then the lightness of the ring against its ground.
# ALL=1: the ten unit views of terrain's round 4 instead. Needs M_Velbert_InfantryRing and its line in DA_Velbert_Tuning.
source D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/mission/content/unreal_run.sh
[ -z "$1" ] && { echo "needs a folder name"; exit 2; }
HERE=$(cygpath -m "$(cd "$(dirname "$0")" && pwd)")
OUT=V:/RR_Velbert/mission/infantry_ring/$1; mkdir -p "$OUT"
SHOTS=$R/Saved/Velbert/shots
rm -f "$SHOTS"/infantry_*.png "$SHOTS"/infantry_units.json
MAP=${MAP:-/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert}
# Own squad: north,east in metres, beside the middle of the picture (420 cm south, 250 cm west of it).
declare -A OWN=([heath]=-62.2,-138.5 [lie_lit]=-8.2,-110.5 [start]=-214.2,-298.5 [ravine1]=85.8,-45.5 [lie_dark]=37.8,109.5)
OWN[ramp1]=$(python -c "import sys; sys.path.insert(0, '$W/bridges'); import brg_plan; x, y = brg_plan.at('r1', 0.0)[:2]; print('%.1f,%.1f' % ((x - 420) / 100, (y - 250) / 100))")
VIEWS="heath:usual lie_lit:usual"
[ -n "$ALL" ] && VIEWS="start:usual start:close ramp1:usual ramp1:close ravine1:usual ravine1:close lie_lit:usual lie_lit:close lie_dark:usual lie_dark:close"
PY="Exec py $HERE/infantry_ring_shots.py"
# Speed 0: the mission clock stands still, so no plane, salvo or attack comes into the pictures.
SCRIPT="Speed 0;Exec scalability 3;Force 90;Cut;Exec DisableAllScreenMessages"
for VIEW in $VIEWS; do
  PLACE=${VIEW%%:*}; ZOOM=${VIEW##*:}; NAME=infantry_${PLACE}_$ZOOM
  SCRIPT+=";Disband;$PY away;$PY rings on;Spawn ${OWN[$PLACE]} Squad_Ger_JagerTruppKar98k;Force 30;$PY view $PLACE $ZOOM;Wait 4;$PY enemy $PLACE;Wait 2.5"
  SCRIPT+=";$PY note ${NAME}_on;Shot ${NAME}_on;Wait 0.3;$PY rings off;Wait 0.6;$PY note ${NAME}_off;Shot ${NAME}_off;Wait 0.3"
  SCRIPT+=";$PY selected;Wait 0.3;$PY note ${NAME}_selected;Shot ${NAME}_selected;Wait 0.5"
done
SCRIPT+=";Quit"
python $W/run_locked.py gpu vel-mission --wait 180 ${DBG:+--debuggame} -- python $W/mission/limit.py 600 "$EDITOR" $R/RTS_Survival.uproject $MAP \
  -game -windowed -ResX=1600 -ResY=900 -unattended -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate \
  -VelbertStart=Lie1Basket "-VelbertScript=$SCRIPT" -abslog=$OUT/game.log > $OUT/game.out 2>&1
echo "exit $?"
grep -a "VELBERT_RING\|RTS_VELBERT infantry_rings\|RTS_VELBERT script \[Spawn\|LogPython: Error\|Fatal error\|Assertion failed" $OUT/game.log | cut -c1-260 | tail -60
mv "$SHOTS"/infantry_*.png "$SHOTS"/infantry_units.json "$OUT"/ 2>/dev/null; ls "$OUT"
python "$HERE/infantry_ring_measure.py" "$OUT"
