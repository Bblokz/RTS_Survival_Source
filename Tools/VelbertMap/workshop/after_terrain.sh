#!/bin/bash
# after_terrain.sh <command...>   runs the command once a job of vel-terrain has held the graphics card for 4 minutes in one go (its map is loaded then)
G=D:/UE5Projects/RTS_Survival/Saved/Paris/locks/gpu.owner; n=0
while [ $n -lt 24 ]; do if grep -q vel-terrain $G 2>/dev/null; then n=$((n+1)); else n=0; fi; sleep 10; done
echo "terrain has held the card for 4 minutes, $(date +%H:%M)"; exec "$@"
