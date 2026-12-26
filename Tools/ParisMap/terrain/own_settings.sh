# own_settings.sh   source this:  . own_settings.sh <name>   then give "$GUS" to every Unreal program (from living2/own_settings.sh).
# "scalability N" saves into GameUserSettings.ini, one file for all games on this PC and the owner's; with "$GUS" a run has a file of its own, written fresh each time.
OWN_DIR=D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/settings; mkdir -p "$OWN_DIR"; OWN="$OWN_DIR/$1.ini"
{ echo "[/Script/RTS_Survival.RTSGameUserSettings]"; echo "bUseVSync=False"; echo "bUseDynamicResolution=False"; echo; echo "[ScalabilityGroups]"; echo "sg.ResolutionQuality=100"
  for g in ViewDistance AntiAliasing Shadow GlobalIllumination Reflection PostProcess Texture Effects Foliage Shading Landscape; do echo "sg.${g}Quality=3"; done; } > "$OWN"
GUS="-GameUserSettingsINI=$OWN"
