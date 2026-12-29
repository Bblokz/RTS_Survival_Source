#!/bin/bash
# Runs the command only when sp_check.py found nothing wrong and the dry run of sp_look.py came to its end. Used by sp_look.sh with SP_AFTER_CHECK=1.
export PATH=/usr/bin:/mingw64/bin:$PATH
if ! grep -q "SP_DONE bad=0" $M/sp_check.log || ! grep -q "SPLOOK ALL DONE" $M/look_dry.log; then echo "import or dry run not good yet: no pictures"; exit 9; fi
exec "$@"
