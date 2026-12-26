#!/bin/sh
# build_sky.sh: only the far skyline (texture, material, seven meshes), as soon as no open Paris map holds the files
cd "$(dirname "$0")"
for t in 1 2 3 4; do
  python wait_free.py Far && LMK_BUILD=sky sh cmdlet.sh run_build.py build_sky
  grep -aq "LMKB DONE skyline bad=\[\] blueprints=7" ../../../../Saved/Paris/landmarks/build_sky.log && ! grep -aq "Error Code 32\|Error saving" ../../../../Saved/Paris/landmarks/build_sky.log && { echo "sky built"; exit 0; }
  echo "try $t failed"
done
exit 1
