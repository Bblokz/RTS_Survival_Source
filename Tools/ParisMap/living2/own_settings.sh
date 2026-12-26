# own_settings.sh   source this:  . own_settings.sh <run name> [saved level 0|3, default 3]   then pass "$GUS" to every Unreal program.
# "scalability N" SAVES the quality and the render size into GameUserSettings.ini, one file for all games on this PC. With "$GUS" a run has a file of its own.
# The file is written fresh each time, so that every run starts from the same known settings. Prints the shared file's hash and time before and after.
OWN_DIR=D:/UE5Projects/RTS_Survival/Saved/Paris/living2/settings; SHARED=D:/UE5Projects/RTS_Survival/Saved/Config/WindowsEditor/GameUserSettings.ini
mkdir -p "$OWN_DIR"; OWN="$OWN_DIR/$1.ini"; OWN_LEVEL=${2:-3}; OWN_RES=100; [ "$OWN_LEVEL" = 0 ] && OWN_RES=50
{ echo "[/Script/RTS_Survival.RTSGameUserSettings]"; echo "bUseVSync=False"; echo "bUseDynamicResolution=False"; echo; echo "[ScalabilityGroups]"; echo "sg.ResolutionQuality=$OWN_RES"
  for g in ViewDistance AntiAliasing Shadow GlobalIllumination Reflection PostProcess Texture Effects Foliage Shading Landscape; do echo "sg.${g}Quality=$OWN_LEVEL"; done; } > "$OWN"
GUS="-GameUserSettingsINI=$OWN"
shared_state() { echo "shared settings file $1 $(date +%H:%M:%S): $(md5sum "$SHARED" | cut -c1-12) written $(stat -c %y "$SHARED" | cut -c12-23) | own file $(basename "$OWN") written $(stat -c %y "$OWN" | cut -c12-23) render size $(grep -h -o "sg.ResolutionQuality=.*" "$OWN" | tr -d '\r')"; }
