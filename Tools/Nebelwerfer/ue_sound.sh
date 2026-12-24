#!/bin/bash
# Runs the sound build (lives in Source/Tools/NebelwerferSound) headless like ue.sh.
exec bash "$(dirname "$0")/ue.sh" ../NebelwerferSound/nw_build_sound.py nw_build_sound 20
