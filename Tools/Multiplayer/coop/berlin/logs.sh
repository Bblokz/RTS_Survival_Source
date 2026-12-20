#!/bin/bash
# Short view of the newest Berlin run: refusals, check lines, errors (menu and known noise removed).
D=$(ls -td /d/UE5Projects/RTS_Survival/Saved/Multiplayer/berlin/play/*/ | head -1); echo $D
for s in host guest; do echo "== $s"; grep -hE 'RTS_NET_SMOKE|RTS_COOP|start refused|Error:|Fatal|text: ' $D/$s.log | grep -viE 'FProtoDeco|trace server|InverseFast|BERLIN_UNIT|RTS_START_PART|Callstack|timed ?progress' | tr -d '\r' | cut -c12-${2:-240} | awk '{k=substr($0,20,70); if(c[k]++<2) print}' | tail -${1:-30}; done
