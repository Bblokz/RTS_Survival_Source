#!/bin/bash
# first_game.sh   proof in the running game (-game, Development) that no wall is grey after lighting, hit and fire; trial actors on an own copy of the map, which goes away at the end. Logs V:/RR_Velbert/decoy/logs/proof_map.log, first_game.log
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/VelbertMap; L=V:/RR_Velbert/decoy/logs; X=$R/Content/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/Decoy_Proof.umap; B=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64
[ "$1" = inside ] || exec python $T/run_locked.py gpu vel-decoy --wait 180 -- sh $T/decoy/first_game.sh inside
W=V:/RR_Velbert/locks/install_window.txt      # run_locked.py looks at the window only before it takes a ticket; this job may have waited since before the window
[ -f $W ] && ! grep -qw vel-decoy $W && { echo "WINDOW: open and vel-decoy is not named, nothing opened"; exit 75; }
N=V:/RR_Velbert/decoy/one_slot/first_game.build; O=RTS_Survival.uproject     # content = steps for decoy_build.py: the trial folder is rebuilt in the same slot, before the proof
if [ -f $N ]; then
  DEC_SUFFIX=_Work DEC_STEPS=$(cat $N) DEC_ONLY='^$' $B/UnrealEditor-Cmd.exe $R/$O -run=pythonscript -script=$T/decoy/decoy_build.py -unattended -nosplash -nosound -NoLiveCoding -AllowCommandletRendering -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$L/first_game_build.log > /dev/null 2>&1
  rm $N; grep -aE "DECOY (STATS|SLOTS|FLAGS|HOLES|LIVE|DONE|FAILED)|Error saving" $L/first_game_build.log | cut -c30-400
  grep -aq "DECOY DONE, failures: none" $L/first_game_build.log || { echo "BUILD FAILED, no proof"; exit 3; }
fi
rm -f V:/RR_Velbert/decoy/game/*.png
cp $R/Content/RTS_Survival/Maps/GerMissions/Ger_Velbert.umap $X || exit 1
$B/UnrealEditor-Cmd.exe $R/RTS_Survival.uproject -run=pythonscript -script=$T/decoy/proof_map.py -unattended -nosplash -nosound -NoLiveCoding -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$L/proof_map.log > /dev/null 2>&1
if grep -a "DECOY proof map" $L/proof_map.log | grep -q "saved True"; then
  timeout 600 $B/UnrealEditor.exe $R/RTS_Survival.uproject /Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/Decoy_Proof -game -windowed -ResX=1600 -ResY=900 -unattended -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate "-ExecCmds=scalability 3,py $T/decoy/first_game.py" -abslog=$L/first_game.log > /dev/null 2>&1
  echo "game exit $?"
else
  echo "NO PROOF MAP"; grep -a "Error" $L/proof_map.log | cut -c1-240 | tail -5
fi
rm -f $X
grep -aE "DECOY|LOOKS|missing bUsed|Default Material will|Fatal" $L/first_game.log | cut -c1-420 | tail -110
