#!/bin/bash
# install.sh [steps] [mesh regex]: puts the tested state into Velbert/Decoy, the folder the map uses. Only in an installation window of `main` (contract section 3). About 5 minutes.
# EXE=UnrealEditor-Cmd.exe: with the Development editor.
# Refuses while a program holds the files; keeps a copy of the old folder and puts it back if the build fails.
cd "$(dirname "$0")" || exit 1
C=/d/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Velbert/Decoy; B=/v/RR_Velbert/decoy/before_install; L=V:/RR_Velbert/decoy/logs/install.log
unset DEC_SUFFIX SUFFIX; export DEC_INSTALL=1
H=$(powershell -NoProfile -File held.ps1 | tr -d '\r'); [ -n "$H" ] && { echo "NOT INSTALLED, files held by: $H"; exit 1; }
[ -n "$EXE" ] || [ -f /d/UE5Projects/RTS_Survival/Binaries/Win64/UnrealEditor-RTS_Survival-Win64-DebugGame.dll ] || { echo "NOT INSTALLED, files held by: nobody, but the DebugGame library is missing (failed link)"; exit 1; }
[ -e "$B" ] && { echo "NOT INSTALLED: $B of an earlier install is still there"; exit 1; }
cp -r --preserve=timestamps "$C" "$B" || { echo "NOT INSTALLED: no copy of the old state"; exit 1; }
START=$(date +%s)
bash ue.sh decoy_build.py install RHI=-AllowCommandletRendering "DEC_STEPS=${1:-materials,meshes,effects,blueprints},slots" "DEC_ONLY=${2:-.}" | grep -E "FAILED|DONE|Error saving|exit|status"
if grep -aq "DECOY DONE, failures: none" $L && ! grep -aq "Error saving" $L && [ "$(stat -c %Y "$C/Materials/M_VEL_Decoy.uasset")" -ge "$START" ]; then
  echo "INSTALLED: $(find "$C" -name '*.uasset' | wc -l) assets, $(find "$C" -name '*.uasset' -newermt "@$START" | wc -l) new"
else
  H=$(powershell -NoProfile -File held.ps1 | tr -d '\r')
  if [ -z "$H" ]; then cp -r --preserve=timestamps "$B/." "$C/"; echo "FAILED, old state put back"; else echo "FAILED, old state NOT put back (held by $H); it is in $B"; fi
  exit 1
fi
