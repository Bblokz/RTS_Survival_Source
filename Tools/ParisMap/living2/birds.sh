#!/bin/bash
# birds.sh <map package>   three pictures of every flock through the player's camera (birds_shots.py), then the marked sheet. Inside a gpu slot.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; LOG=$R/Saved/Paris/living2/logs/birds_shots$LOW.log; Q="scalability 3"; [ -n "$LOW" ] && Q="scalability 0, sg.ShadowQuality 0, sg.PostProcessQuality 0, sg.TextureQuality 0, sg.EffectsQuality 0"
. D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2/own_settings.sh birds$LOW ${LOW:+0}; shared_state before
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" $R/RTS_Survival.uproject "/Game/${1#*/Game/}" -game -unattended -nosplash -RenderOffscreen -windowed -ResX=1600 -ResY=900 \
  -nosound "$GUS" -NoLoadingScreen -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate "-ExecCmds=r.SetRes 1600x900w, t.MaxFPS 30, $Q, py $R/Source/Tools/ParisMap/living2/birds_shots.py" -abslog=$LOG > /dev/null 2>&1
echo "exit $?"; shared_state after; grep -E "PARLIV2|LogPython: Error" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-600
python $R/Source/Tools/ParisMap/living2/birds_sheet.py
