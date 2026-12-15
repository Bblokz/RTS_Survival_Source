#!/bin/bash
# Pictures vehicles wearing their veterancy camo (list entries end in |Veterancy=<level index>), offscreen.
# Usage: run_veterancy_camo_capture.sh <list> <output folder>
HERE="$(cd "$(dirname "$0")" && pwd)"
UE_CMD="${UE_CMD:-D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe}" \
EXPOSURE_BIAS="${EXPOSURE_BIAS:-2.0}" "$HERE/../UnitPortraits/run_capture.sh" "$1" "$2" -UnitPortraitShots=0 -UnitPortraitRtsView -UnitPortraitFixedExposure
