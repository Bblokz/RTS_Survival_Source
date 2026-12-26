# Sourced by the run scripts. The engine saves quality and window size on exit, by default into the owner's own
# Saved/Config/WindowsEditor/GameUserSettings.ini. This gives the run a copy of its own, removed when the script ends.
SETTINGS_DIR=D:/UE5Projects/RTS_Survival/Saved/GammaCannon/settings
OWN_SETTINGS="$SETTINGS_DIR/$$_$(date +%H%M%S).ini"
mkdir -p "$SETTINGS_DIR"
cp D:/UE5Projects/RTS_Survival/Saved/Config/WindowsEditor/GameUserSettings.ini "$OWN_SETTINGS" || exit 1
trap 'rm -f "$OWN_SETTINGS"' EXIT
