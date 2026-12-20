#!/bin/bash
# Short result of the newest play run: only the Berlin checks, refusals, crashes and network errors.
D=$(ls -td /d/UE5Projects/RTS_Survival/Saved/Multiplayer/berlin/play/*/ | head -1); echo "$D"
for s in host guest; do echo "== $s"; grep -E 'SMOKE BERLIN (check|away)|refused|Fatal|Assertion failed|ConnectionLost|RTS_COOP|LogCoop' "$D/$s.log" | sed -E 's/^\[[^]]*\.([0-9.]+:[0-9]+)\]\[ *[0-9]+\]/\1 /; s/RTS_NET_SMOKE //; s/run=[0-9a-f]+ //; s/LogTemp: Display: //' | cut -c1-${2:-260} | tail -${1:-30}; done
