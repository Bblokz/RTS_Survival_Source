#!/bin/bash
# chain3.sh <file with R3-END in it>: after the import the route test (no picture), then the pictures
D=/d/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath
until grep -q "R3-END\|R3 stopped\|exited" "$1"; do sleep 5; done
grep -q "left 0" "$1" || { echo "CHAIN3 stopped, import not complete"; exit 1; }
sh $D/cmdlet.sh ue_verify.py verify_r3 110 40 | grep -a "VERIFY\|exit" | cut -c1-400
bash $D/nav.sh r3 req_round3.py 2>&1 | cut -c1-700
echo NAV3-END
bash $D/look.sh u3 req_who.py req_pics.py 2>&1 | cut -c1-260
echo CHAIN3-END
