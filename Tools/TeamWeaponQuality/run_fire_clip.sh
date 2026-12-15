#!/bin/bash
# Short low-res video of team weapon fire anims: the crew audit fires each gun; -TWQualityFireClip saves a frame every
# 30 Hz game tick while the fire montage plays (first 2 shots), from a fixed 3/4 rear camera. Needs a GPU (no nullrhi).
# Usage: run_fire_clip.sh <label> <comma separated squad subtypes> [height px, default 360]
# Frames: Saved/TWQuality/<label>/clip_*.png, video: Saved/TWQuality/<label>.mp4 (one titled segment per gun).
LABEL=$1; SQUADS=$2; HEIGHT=${3:-360}
PROJECT_DIR=/d/UE5Projects/RTS_Survival
EDITOR=${TWQC_EDITOR:-/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe}
MAP=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall
cd "$PROJECT_DIR" || exit 1
OUT="Saved/TWQuality/$LABEL"
rm -rf "$OUT" "Saved/TWCrewAnims/$LABEL"; mkdir -p "$OUT" "Saved/TWCrewAnims/$LABEL"
MSYS_NO_PATHCONV=1 timeout 2700 "$EDITOR" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" "$MAP" -game -unattended -nop4 \
  -nosound -RenderOffscreen -windowed -ResX=1280 -ResY=720 -DisablePlugins=Fab -benchmark -fps=30 \
  "-ExecCmds=r.TextureStreaming 0" -TeamWeaponQualityValidate "-TWQualityDir=D:/UE5Projects/RTS_Survival/$OUT" \
  -TWQualityAt=16796,-15808 -TWQualitySearchCm=0 "-TWQualitySquads=$SQUADS" -TWQualityTows=None:None \
  -TWQualityCrewAnims -TWQualityCrewFireOnly -TWQualityFireClip \
  "-TWQualityCrewAnimDir=D:/UE5Projects/RTS_Survival/Saved/TWCrewAnims/$LABEL" \
  "-abslog=D:/UE5Projects/RTS_Survival/Saved/Logs/TWFireClip_$LABEL.log" > /dev/null 2>&1
echo "$LABEL exit $? frames $(ls $OUT/clip_*.png 2>/dev/null | wc -l)"
# One segment per gun with its name burnt in, then concatenated.
SEG="$OUT/segments"; mkdir -p "$SEG"; : > "$SEG/list.txt"
for SQ in ${SQUADS//,/ }; do
  ls "$OUT"/clip_${SQ}_*.png > /dev/null 2>&1 || { echo "no frames for $SQ"; continue; }
  NAME=${SQ#Squad_}; NAME=${NAME//_/ }
  ffmpeg -y -loglevel error -framerate 30 -i "$OUT/clip_${SQ}_%03d.png" \
    -vf "scale=-2:$HEIGHT,drawtext=text='$NAME':x=10:y=10:fontsize=18:fontcolor=white:box=1:boxcolor=black@0.5" \
    -c:v libx264 -pix_fmt yuv420p -crf 30 "$SEG/$SQ.mp4"
  echo "file '$SQ.mp4'" >> "$SEG/list.txt"
done
ffmpeg -y -loglevel error -f concat -safe 0 -i "$SEG/list.txt" -c copy "$OUT.mp4" && ls -la "$OUT.mp4"
