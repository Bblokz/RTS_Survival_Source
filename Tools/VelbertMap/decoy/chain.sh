#!/bin/bash
# chain.sh <round> [ONLY regex] [steps]: build, logic test, stills on the real map, film; one job after the other, so only one of mine waits in the queue.
cd "$(dirname "$0")"; S=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall; N=$1
DO=${DO:-build,test,pics,film}
wait_free() { while H=$(powershell -NoProfile -File held.ps1 | tr -d '\r'); [ -n "$H" ]; do [ "$H" != "$OLD" ] && echo "$(date +%T) held by: $H"; OLD=$H; sleep 8; done; }   # a game that shows my actors keeps their files open
export DEC_SUFFIX=$SUFFIX                                                        # SUFFIX=_Work: trial folder; empty = the folder the map uses
case $DO in *build*) [ -z "$SUFFIX" ] && wait_free; LINES_OUT=25 bash ue.sh decoy_build.py build_$N RHI=-AllowCommandletRendering "DEC_STEPS=${3:-materials,meshes,effects,blueprints,slots}" "DEC_ONLY=$2" | cut -c1-220; echo "=== BUILT";; esac
case $DO in *test*) sh gpu.sh decoy_play.py test_$N KIND=ue MODE=logic LIE_Y=16000 MAP=$S LIMIT=600 | grep -E "FAIL|RESULT|NAV|ERROR|ended"; echo "=== TESTED";; esac
case $DO in *pics*) sh gpu.sh decoy_pics.py pics_$N REAL=1 LIMIT=2400 "SHOTS=$SHOTS" | grep -v PLACED | tail -5; echo "=== PICTURES";; esac
case $DO in *film*) sh gpu.sh decoy_play.py film_$N KIND=gpu MODE=film MAP=$S LIMIT=1200 | tail -8; echo "=== FILMED";; esac
