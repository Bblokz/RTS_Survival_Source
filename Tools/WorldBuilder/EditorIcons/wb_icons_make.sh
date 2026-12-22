#!/bin/sh
# Renders and finishes icons: go.sh [Name,Name] [samples]. Without names it makes them all.
HERE=$(cd "$(dirname "$0")" && pwd -W 2>/dev/null || pwd)
OUT="$HERE/../../../../Saved/WorldBuilder/ui_design/work/render"
"${BLENDER:-D:/Blender/BlenderSoftware/4.0/blender.exe}" -b --factory-startup -t 8 --python "$HERE/wb_icon_render.py" -- "$OUT" "${2:-64}" 512 $1 2>&1 | grep -E "^ICON|Error|error|File \"" 
python "$HERE/wb_icon_finish.py" "$OUT" $1
