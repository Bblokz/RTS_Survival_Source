#!/bin/bash
# landmark_match.sh <name>   host and guest on the real Coop_Paris (only read), no graphics card, silent: the host shoots at the Arc far beyond the old health, the guest leaves after 60 s and comes back. About 8 minutes.
# Uses the mission's play_paris.ps1 and the leaving guest of ruins-fall's RuinFallProbe, without its shots at houses.
export MSYS_NO_PATHCONV=1; R=D:/UE5Projects/RTS_Survival; S=$R/Source/Tools/ParisMap/living2; O=$R/Saved/Paris/living2/logs/landmark_match_$1.txt
if [ "$2" != inside ]; then
  powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/ParisMap/ruinfall/match_running.ps1 -Seconds 3600 || exit 75
  python $R/Source/Tools/ParisMap/run_locked.py ue paris-living2 --wait 120 -- "C:/Program Files/Git/bin/bash.exe" $S/landmark_match.sh $1 inside > $O 2>&1; echo "exit $?"
  D=$(grep -o "MATCHDIR .*" $O | cut -c10- | tr -d '\r'); [ -z "$D" ] && { tail -5 $O; exit 1; }
  echo "$D"; python $S/landmark_read.py "$D"; exit
fi
powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/ParisMap/ruinfall/match_running.ps1 || exit 75
powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/ParisMap/mission/play_paris.ps1 -Case Play -Map real -Blind guest -Minutes 14 \
  -Extra "-RTSRuinFall=Match -RTSRuinFallNoShots -RTSRuinFallLeaves=1 -ini:Engine:[/Script/PythonScriptPlugin.PythonScriptPluginSettings]:+StartupScripts=$S/landmark_match.py"
RC=$?; echo "MATCHDIR $(ls -dt $R/Saved/Paris/mission/play/*_Play | head -1)"; exit $RC
