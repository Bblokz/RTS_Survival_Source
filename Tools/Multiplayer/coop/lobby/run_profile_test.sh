#!/bin/bash
# The player profile in two rendered games, then again after a restart. usage: run_profile_test.sh [width height]
# Logs and shots: Saved/Multiplayer/profile_ui/. Every run has profile files of its own name, so the developer's
# choices are not touched and an earlier run cannot fill anything in.
PROJECT=D:/UE5Projects/RTS_Survival
EDITOR=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe
W=${1:-1280}; H=${2:-720}; RUN=$(date +%m%d%H%M%S)
OUT=$PROJECT/Saved/Multiplayer/profile_ui; export COOP_SHOTS=$OUT/${H}_
MENU=/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame
export MSYS_NO_PATHCONV=1
mkdir -p "$OUT"
for ROLE in host guest; do
  printf '[/Script/RTS_Survival.RTSGameUserSettings]\nM_PlayerName="%s"\n' "Old Fox $ROLE" > "$OUT/${ROLE}_settings.ini"
done
run() {
  COOP_ROLE=$1 "$EDITOR" "$PROJECT/RTS_Survival.uproject" $MENU -game -windowed -ResX=$W -ResY=$H -WinX=$2 -WinY=40 \
    -ExecCmds="py $PROJECT/Source/Tools/Multiplayer/coop/lobby/player_profile_game_test.py" -unattended -nosplash -nosound \
    -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -RTSLobbyProfile=ui_${RUN}_$1 \
    -GameUserSettingsINI="$OUT/$1_settings.ini" -abslog="$OUT/$1_$PROFILE_PHASE.log"
}
for PROFILE_PHASE in first again; do
  export PROFILE_PHASE
  run host 0 & HOST=$!
  sleep 25
  run guest $((W + 10)) & GUEST=$!
  wait $HOST; wait $GUEST
  echo "== $PROFILE_PHASE"
  grep -hoE "COOPTEST .*(RESULT|stuck|script error|units|scroll).*" "$OUT/host_$PROFILE_PHASE.log" "$OUT/guest_$PROFILE_PHASE.log"
done
echo "profile files: Saved/SaveGames/LobbyProfile*_ui_$RUN*"
