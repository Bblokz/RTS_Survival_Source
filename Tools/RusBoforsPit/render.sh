#!/bin/bash
# render.sh [A,B]   pictures of the concept scenes in a throwaway offscreen editor (nothing saved)
export MSYS_NO_PATHCONV=1 PR_ONLY="$1" PR_ORIGIN="${PR_ORIGIN:-start}" PR_OFFSET="${PR_OFFSET:-0,4500}" PR_RES="${PR_RES:-3200,1800}"
MAP="${MAP:-/Engine/Maps/Entry}"
timeout 540 "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" \
 "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=$MAP" -ExecCmds="py D:/UE5Projects/RTS_Survival/Source/Tools/RusBoforsPit/bp_render.py" \
 -unattended -nosplash -nosound -RenderOffscreen -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=D:/UE5Projects/RTS_Survival/Saved/RusBoforsPit/render.log
grep -E "PR_RENDER (error|import|prop|done|unknown|origin|built)|LogPython: Error|Fatal|Assertion" /d/UE5Projects/RTS_Survival/Saved/RusBoforsPit/render.log | cut -c1-240 | head -50
