#!/bin/bash
# Films kinds of spines attacking in Coop_Paris, near and as the players see them. usage: film.sh "lancet|tusk|scythe|quill|edge_scythe|edge_quill ..."|all [gpu|null]
# edge_* = a short one with the foot outside the picture: the box of the mesh must be large enough for the blade.
# null (default) = dry run without the graphics card: says whether it attacks, makes no film. gpu = one place in the queue for all kinds, one start of the game each.
# Output: Saved/PurpleFaction/units/spines/film/<kind>.mp4, match_<kind>.png (from the camera of a match, almost into the sun); the single pictures are removed.
R=D:/UE5Projects/RTS_Survival; H=$R/Source/Tools/PurpleDeathGrowth/spines; O=$R/Saved/PurpleFaction/units/spines
KINDS="$1"; [ "$1" = all ] && KINDS="lancet tusk scythe quill"
MODE=${2:-null}
if [ $MODE = gpu ] && [ -z "$LOCKED" ]; then
  MSYS_NO_PATHCONV=1 LOCKED=1 python $R/Source/Tools/ParisMap/run_locked.py gpu pd-spines --wait 900 --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" -l $H/film.sh "$KINDS" gpu
  exit $?
fi
cd $R; python $H/film.py > /dev/null; mkdir -p $O/film
export MAP=/Game/RTS_Survival/Maps/COOP/Coop_Paris
for kind in $KINDS; do
  SCRIPT=$H/scripts/film_$kind.txt; RUN=film_$kind
  if [ $MODE = null ]; then RUN=dry_$kind; grep -v " shot " $SCRIPT > $O/film/dry_$kind.txt; SCRIPT=$O/film/dry_$kind.txt; fi
  # The two that stand are filmed without lancets under their victims
  SET="[/Script/RTS_Survival.PurpleDeathGrowthSettings]"; CALM=""; case $kind in *scythe|*quill) CALM="-ini:Game:$SET:Spines=(LancetSeconds=(X=900,Y=900))";; esac
  EXTRA="-PurpleDeathDifficulty=1 -PurpleDeathAmbush=0 -ini:Game:$SET:Normal=(RootSpines=0) $CALM" bash $H/play.sh $SCRIPT $RUN $MODE
  [ $MODE = null ] && continue
  mv $O/runs/film_$kind/match_$kind.png $O/film/ 2>/dev/null
  ffmpeg -v error -y -framerate 30 -pattern_type sequence -i $O/runs/film_$kind/f%05d.png -c:v libx264 -crf 18 -pix_fmt yuv420p $O/film/$kind.mp4 && rm -f $O/runs/film_$kind/f*.png
  ls -la $O/film/$kind.mp4
done
