#!/bin/bash
# corners.sh <label> <rounds> <mask>... : only the three scenes with building-size blocks, for each RTS.SmoothDriving mask, interleaved. Then short.py per mask.
cd /d/UE5Projects/RTS_Survival; L=$1; N=$2; shift 2
sed '/^one crowd_mix\|^one orders_/d' Source/Tools/SmoothDriving/run.sh > Saved/SmoothDrive/run_blocks.sh
for r in $(seq $N); do for m in "$@"; do SMOOTH=$m bash Saved/SmoothDrive/run_blocks.sh ${L}_${m}_$r & done; wait; done
