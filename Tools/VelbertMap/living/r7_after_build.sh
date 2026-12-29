#!/bin/bash
# r7_after_build.sh   waits for trial_r7, then placing test of the round 7 set on my own copy (no graphics card)
T=V:/RR_Velbert/living/logs; until grep -q "^exit" $T/trial_r7.txt; do sleep 10; done
grep -q "TRIAL R7 DONE errors: 0" $T/trial_r7.txt || { echo "trial build not clean"; cat $T/trial_r7.txt | tail -20; exit 1; }
cd "$(dirname "$0")"; VEL_LIV_TRIAL=1 VEL_DEV=1 bash test.sh place 900
