#!/bin/bash
# run_turn.sh   everything that needs the graphics card in ONE turn (run it with run_locked.py gpu ... --debuggame): pictures after standing still (lowest settings
# and normal), then atmo_death_test.py: units in the fog, unseen ground, sound settings, one house death.  About 10 minutes; a step that no longer fits is skipped and
# named.  Needs the test maps of run_prepare.sh.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; A=$R/Source/Tools/ParisMap/atmosphere; W=$R/Saved/Paris/atmo/turn; L=$R/Saved/Paris/atmo/logs; S=$R/Saved/PerfAudit/Shots; M=/Game/RTS_Survival/Maps/COOP
P=$R/Source/Tools/PerfAudit/run_gpu_probe.sh
mkdir -p $W; T0=$SECONDS; exec > $W/turn.txt 2>&1; date
left() { echo "== $1 at $((SECONDS - T0)) s"; [ $((SECONDS - T0)) -lt $2 ] || { echo "SKIPPED: $1, no time left"; return 1; }; }
for i in $(seq 60); do [ -f $W/ready ] && break; sleep 5; done; [ -f $W/ready ] || { echo "FAIL: the test maps are not ready"; exit 1; }
export BIN=DebugGame
H="t.MaxFPS 60&sg.EffectsQuality 3&sg.ShadowQuality 3&sg.PostProcessQuality 3&sg.TextureQuality 3&ShowFlag.PostProcessMaterial 0"; X="t.MaxFPS 60&sg.EffectsQuality 0&sg.ShadowQuality 0&sg.PostProcessQuality 0&sg.TextureQuality 0&ShowFlag.PostProcessMaterial 0"
if left "pictures" 400; then          # lowest settings after 5 s, normal after 10 s (the long standing test was the first turn)
  bash $P PAtmo_turn $M/TMP_ParisAtmo "-PerfProbeViews=$(sed -n 1p $W/views4.txt)" "-PerfProbeVariants=$X|$H" -PerfProbeFov=90 -PerfProbeRepeats=1 -PerfProbeFrames=10 -PerfProbeWarmup=300 | grep "exit=\|RESULT"
  i=0; for n in $(sed -n 2p $W/views4.txt); do mv -f $S/PAtmo_turn_view$i.png $W/${n}_low.png; mv -f $S/PAtmo_turn_view${i}_var1.png $W/$n.png; i=$((i+1)); done
fi
if left "house death, sound, fog of war" 900; then
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe" $R/RTS_Survival.uproject \
    "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" "-ExecCmds=py $A/atmo_death_test.py" \
    -unattended -nosplash -NoLiveCoding -deterministicaudio -DisablePlugins=Fab,BpGeneratorUltimate -ResX=1600 -ResY=900 -abslog=$L/death.log > /dev/null 2>&1
  echo "exit $?"; grep -E "PARATMO DEATH|Fatal" $L/death.log | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-900
fi
# the cost: run_cost.sh, on a quiet PC
echo "== end at $((SECONDS - T0)) s"
