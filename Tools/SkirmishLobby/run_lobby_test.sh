#!/bin/sh
# Presses through the skirmish lobby in a game of its own (see skirmish_lobby_game_test.py) and prints the result.
# Usage: run_lobby_test.sh [width height]. Uses the graphics card through the shared queue; SKLOBBY_CASES picks the cases.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; O=$R/Saved/SkirmishLobby; W=${1:-1920}; H=${2:-1080}
mkdir -p $O; rm -f $O/lobby_game.log
/e/Python11/python.exe $R/Source/Tools/ParisMap/run_locked.py gpu skirmish-lobby -- \
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe" $R/RTS_Survival.uproject \
  /Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame -game -windowed -ResX=$W -ResY=$H -ForceRes -RenderOffscreen \
  "-ExecCmds=py $R/Source/Tools/SkirmishLobby/skirmish_lobby_game_test.py" -unattended -nosplash -nosound -NoLiveCoding \
  -DisablePlugins=Fab,BpGeneratorUltimate -RTSLobbyProfile=SkirmishLobbyTest \
  -ini:Engine:[/Script/Engine.Engine]:LocalPlayerClassName=/Script/RTS_Survival.RTSLanLocalPlayer \
  -ini:Engine:[OnlineSubsystem]:DefaultPlatformService=NULL -ini:Engine:[OnlineSubsystemNull]:bEnabled=true \
  -abslog=$O/lobby_game.log > $O/lobby_run.log 2>&1
grep -oE "SKLOBBY .*" $O/lobby_game.log
grep -E "Fatal error|Assertion failed|Ensure condition|Error: " $O/lobby_game.log | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-240 | sort | uniq -c | sort -rn | head -15
if grep -q "SKLOBBY done" $O/lobby_game.log && ! grep -q "SKLOBBY FAIL" $O/lobby_game.log; then echo "lobby test passed"; else echo "lobby test FAILED"; exit 1; fi
