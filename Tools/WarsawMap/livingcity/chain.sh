#!/bin/sh
# New reach of the smoke, dry run on the newest map, then the map test; each takes its own place in the queue.
D=D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/livingcity; export WAIT=200
sh $D/run_headless.sh $D/atmo_build.py atmo_reach only=materials,reach && sh $D/dry_run.sh && sh $D/test.sh map 1150
