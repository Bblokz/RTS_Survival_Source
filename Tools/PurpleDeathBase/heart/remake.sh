#!/bin/bash
# Import, Blueprint and shaders again after meshes.sh, in one place of the queue. No graphics card.
R=D:/UE5Projects/RTS_Survival; HERE=$R/Source/Tools/PurpleDeathBase/heart
if [ -z "$PDH_INSIDE" ]; then
  export PDH_INSIDE=1 PDH_FRESH=1
  exec E:/Python11/python.exe $R/Source/Tools/ParisMap/run_locked.py ue pd-heart --wait 90 --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" $HERE/remake.sh
fi
export PATH=/usr/bin:/mingw64/bin:$PATH
PDH_ONLY=${PDH_ONLY:-textures,materials,meshes} bash $HERE/ue.sh ue_heart_assets.py && bash $HERE/ue.sh ue_heart_bp.py uecp | grep -v "PDHEART node" && bash $HERE/compile.sh
