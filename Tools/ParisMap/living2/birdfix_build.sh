#!/bin/bash
# birdfix_build.sh   waits until the Shipping build is gone, then builds the bird repair on copies (req_birdfix.py). No graphics card.
# The slot can come late, when the next Shipping build already runs: the request then stops before it saves, and this waits again. Three tries at most.
R=D:/UE5Projects/RTS_Survival; OK=$R/Saved/Paris/living2/logs/birdfix_ready; rm -f $OK
for TRY in 1 2 3; do
  while grep -q "shield-rails-ship" $R/Saved/Paris/locks/build.owner 2>/dev/null; do sleep 20; done
  echo "try $TRY, Shipping build gone $(date +%H:%M:%S)"
  LIV2_NAME=birdfix LIV2_KEEP=1 bash $R/Source/Tools/ParisMap/living2/session.sh ue 900 $R/Source/Tools/ParisMap/living2/req_birdfix.py > $R/Saved/Paris/living2/logs/birdfix_build.txt 2>&1; RC=$?
  cat $R/Saved/Paris/living2/logs/birdfix_build.txt
  [ -f $OK ] && exit 0
  grep -q "STOP: the Shipping build runs" $R/Saved/Paris/living2/logs/birdfix_build.txt || exit $RC      # a real fault: do not repeat
done
exit 1
