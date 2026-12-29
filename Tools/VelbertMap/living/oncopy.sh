#!/bin/bash
# oncopy.sh <command...>   Inside a slot: copies the newest Ger_Velbert to my own scratch map, runs the command, deletes the copy. The original stays free for terrain.
M=D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Maps/GerMissions; X=$M/Ger_Velbert/Scratch
W=V:/RR_Velbert/living/test/wait_round5      # while this file is newer than the map, terrain is about to save: the placing test gives up at once and is run again later
case "$*" in *test_place*) [ -e $W ] && [ $M/Ger_Velbert.umap -ot $W ] && { echo "not now: terrain saves the map"; exit 3; };; esac
trap 'rm -f "$X/Living_Scratch.umap"; rmdir "$X" 2>/dev/null' EXIT
mkdir -p $X; cp $M/Ger_Velbert.umap $X/Living_Scratch.umap || exit 1
echo "copy of the map of $(date -r $M/Ger_Velbert.umap +%H:%M)"
"$@"
