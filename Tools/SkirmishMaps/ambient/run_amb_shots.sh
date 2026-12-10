#!/bin/sh
# Throwaway GPU editor: PIE pictures of the Dom ambient setups on SK_Domruine (never saves the map).
# usage: AMB_TAG=w2 [AMB_PARAMS='{"DustAlpha":0.3}'] sh run_wind_shots.sh
# Waits for >= 25 GB free commit first (a load under memory pressure fails with GetLastError=1455).
R=D:/UE5Projects/RTS_Survival
for i in $(seq 1 160); do
  f=$(powershell -NoProfile -Command "[int]((Get-CimInstance Win32_OperatingSystem).FreeVirtualMemory/1024)" | tr -d '\r')
  [ "$f" -ge 25000 ] && break
  sleep 15
done
echo "free commit ${f} MB"
LOG=$R/Saved/SkirmishMaps/Domruine/ambient/amb_shots_${AMB_TAG:-a1}.log
timeout 1500 "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe" \
  $R/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/Skirmish/SK_Domruine" \
  "-ExecCmds=py $R/Source/Tools/SkirmishMaps/ambient/dom_amb_shots.py" -RenderOffscreen -unattended -nosplash -NoSound \
  -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -abslog=$LOG > /dev/null 2>&1
echo "exit $?"
grep "AMB_SHOTS\|Critical error\|GetLastError=1455" $LOG | cut -c1-400 | head -12
