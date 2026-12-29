#!/bin/sh
# map_round.sh [names joined by +]: one turn of the graphics card: import the changed meshes (VG_ONLY, if set), then the stills on an own copy of Ger_Velbert. The copy is deleted at the end.
#   VG_ONLY=PostBanks,Place python ../run_locked.py gpu vel-guns --wait 180 --debuggame -- sh map_round.sh
export MSYS_NO_PATHCONV=1 SHOTS=$1
R=D:/UE5Projects/RTS_Survival; H=$R/Source/Tools/VelbertMap/guns
[ -n "$VG_ONLY" ] && sh $H/ue.sh $H/ue_build.py build3 VG_STEPS=${VG_STEPS:-meshes} "VG_ONLY=$VG_ONLY"        # VG_TRIAL=1: into Guns/Trial, shown in the pictures instead of the real ones
[ -n "$VG_ONLY" ] && { grep -qa "VELGUNS RESULT OK" V:/RR_Velbert/guns/logs/build3.log || { echo "import failed, no test and no pictures"; exit 1; }; }
[ -n "$PLAY" ] && KIND=ue MAP=/Game/RTS_Survival/Maps/ToCopy/RTS_ToCopySmall sh $H/gpu.sh guns_play.py $PLAY inside   # PLAY=<log name>: the logic test as well
M=$R/Content/RTS_Survival/Maps/GerMissions; X=$M/Ger_Velbert/Scratch
mkdir -p $X; cp $M/Ger_Velbert.umap $X/Guns_Scratch.umap || exit 1
KIND=gpu sh $H/gpu.sh guns_map_pics.py map_pics inside
rm -f $X/Guns_Scratch.umap; rmdir $X 2>/dev/null
exit 0
