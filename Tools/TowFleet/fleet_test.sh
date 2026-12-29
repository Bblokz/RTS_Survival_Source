#!/bin/bash
# fleet_test.sh <label> <Squad_X ...> : tow_test.sh for many guns, two at a time (one gun has the test map to itself).
LABEL=$1; shift; H=$(dirname $0)
printf '%s\n' "$@" | xargs -P 2 -I{} bash -c "bash $H/tow_test.sh ${LABEL}_{} ${MODE:-1} ${TRUCK:-Tank_Sdkfz250}:{}"
