#!/bin/sh
# Load check of the whole kit, then the falling tests without graphics: one slot.
#   python ../run_locked.py ue tenements --debuggame -- sh check_fall.sh
H=$(dirname "$0")
sh "$H/ten_cmd.sh" war_verify.py verify -nullrhi | grep "VERIFY" | tail -1 | cut -c1-1500
sh "$H/ten_test_null.sh" death+death2 420 8
