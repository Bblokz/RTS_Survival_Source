#!/bin/bash
# Two rendered game windows play host and guest through the co-op screens. Logs and shots: Saved/Multiplayer/lobby_ui/.
# Uses the Development editor build; nothing else may be running that needs the LAN discovery port.
PROJECT=D:/UE5Projects/RTS_Survival
EDITOR=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe
OUT=$PROJECT/Saved/Multiplayer/lobby_ui
MENU=/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame
export MSYS_NO_PATHCONV=1; STAMP=$(date +%m%d%H%M%S)
mkdir -p "$OUT"; rm -f "$OUT"/host_*.png "$OUT"/guest_*.png
# Own settings files: the typed names must not land in the developer's, and both start without one.
rm -f "$OUT"/host_settings.ini "$OUT"/guest_settings.ini
run() {
  COOP_ROLE=$1 "$EDITOR" "$PROJECT/RTS_Survival.uproject" $MENU -game -windowed -ResX=1280 -ResY=720 -WinX=$2 -WinY=40 \
    -ExecCmds="py $PROJECT/Source/Tools/Multiplayer/coop/lobby/coop_lobby_game_test.py" -unattended -nosplash -nosound \
    -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -RTSLobbyProfile=coop_${STAMP}_$1 -GameUserSettingsINI="$OUT/$1_settings.ini" -abslog="$OUT/$1.log"
}
run host 0 & HOST=$!
sleep 25
run guest 1290 & GUEST=$!
wait $HOST; echo "host exit $?"
wait $GUEST; echo "guest exit $?"
grep -h "COOPTEST" "$OUT/host.log" "$OUT/guest.log" | grep -oE 'COOPTEST.*'
