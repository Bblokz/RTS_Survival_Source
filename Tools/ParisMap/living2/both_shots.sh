#!/bin/bash
# both_shots.sh <map package> <run prefix> [flight]   in one graphics slot: every kind, the 12 places, the flocks, the 12 places at the lowest settings, the sound flight
G=D:/UE5Projects/RTS_Survival/Saved/Paris/living2/logs/not_ready
[ -f $G ] && { echo "STOP: the scene is not ready, slot given back"; exit 8; }
D=D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2
bash $D/game_shots.sh $2_12 "$1" 12 || exit 9
bash $D/birds.sh "$1"
LOW=1 bash $D/birds.sh "$1"
[ "$3" = flight ] && bash $D/flight.sh "$1"
CHECKED=1 bash $D/game_shots.sh $2_kinds "$1" kinds
CHECKED=1 LOW=1 bash $D/game_shots.sh $2_low "$1" 12
[ -n "$SPOTS" ] && CHECKED=1 LOW=1 bash $D/game_shots.sh $2_spots "$1" "$SPOTS"      # normal zoom at the lowest settings, "x,y;x,y"
exit 0
