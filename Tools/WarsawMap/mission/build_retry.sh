#!/bin/bash
# build_retry.sh <tag>: Development build; while another session's half-written files break it, tries again.
# Success = a DLL newer than the start of the build and no error in the log (this build tool prints no result line).
R=/d/UE5Projects/RTS_Survival; DLL=$R/Binaries/Win64/UnrealEditor-RTS_Survival.dll
for TRY in 1 2 3 4 5 6; do
  L=$R/Saved/Warsaw/mission/logs/build_$1_t$TRY.log
  # No header may be younger than two minutes, or the header tool sees half of a change.
  while [ -n "$(find $R/Source/RTS_Survival -name '*.h' -mmin -2 | head -1)" ]; do sleep 20; done
  START=$(date +%s)
  bash $R/Source/Tools/WarsawMap/mission/build.sh $1_t$TRY
  if [ "$(stat -c %Y $DLL 2>/dev/null || echo 0)" -gt "$START" ] && ! grep -qE "\): (fatal )?error|error LNK|fatal error" $L; then echo "BUILD_OK $(stat -c %y $DLL)"; exit 0; fi
  echo "try $TRY failed $(date +%H:%M)"; grep -E "error" $L | grep -o "Source.[^(]*" | sort | uniq -c | sort -rn | head -5
  # My own files broke it: stop, only I can repair that.
  grep -E "\): (fatal )?error" $L | grep -qi "Missions.Warsaw" && { echo MY_ERROR; exit 1; }
  sleep 30
done
exit 1
