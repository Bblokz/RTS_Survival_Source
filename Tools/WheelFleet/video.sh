#!/bin/bash
# video.sh [run label] [extra Unreal switches]
source "$(dirname -- "${BASH_SOURCE[0]}")/course.sh"
setup_test video gpu video.sh "$@"
shift 2
command -v ffmpeg >/dev/null
command -v ffprobe >/dev/null
FIXED_FLAGS=(-benchmark -fps=30 '-dpcvars=t.MaxFPS=0,r.VSync=0,r.ScreenshotDelegate=0')

for variant in trial regular; do
  frames="$OUTPUT/$variant"
  log="$OUTPUT/$variant.log"
  mkdir -- "$frames"
  play "$variant" course 1 "$log" gpu "$@" "-RGWheelVideoDir=$frames"
  finish_game "$log"
done

ffmpeg -hide_banner -loglevel error -nostdin \
  -framerate 30 -start_number 0 -i "$OUTPUT/trial/frame_%04d.png" \
  -framerate 30 -start_number 0 -i "$OUTPUT/regular/frame_%04d.png" \
  -filter_complex '[0:v][1:v]concat=n=2:v=1:a=0[video]' -map '[video]' \
  -c:v libx264 -preset fast -crf 18 -pix_fmt yuv420p -movflags +faststart "$OUTPUT/puma_wheels.mp4"
python "$WHEEL_TOOLS/summarize.py" "$LABEL" video
