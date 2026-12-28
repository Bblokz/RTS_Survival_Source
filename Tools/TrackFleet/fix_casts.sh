#!/bin/bash
# fix_casts.sh : the Blueprints that only started their vehicle with their own old animation Blueprint now accept every track animation.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; P=/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle
while read -r BP FROM; do [ -z "$BP" ] && continue
  mkdir -p $R/Saved/TrackFleet/backup/blueprints; cp -n "$R/Content/${BP#/Game/}.uasset" $R/Saved/TrackFleet/backup/blueprints/
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $R/RTS_Survival.uproject -run=BlueprintCastRetarget \
    -Blueprint=$BP -From=$P/$FROM -To=/Script/RTS_Survival.TrackedAnimationInstance -nullrhi -unattended -nosound -nop4 \
    -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$R/Saved/TrackFleet/logs/cast.log > /dev/null 2>&1
  echo "${BP##*/} exit $?"; grep -E "BlueprintCastRetarget: " $R/Saved/TrackFleet/logs/cast.log | sed 's/.*Retarget: //' | sort -u | cut -c1-160
done
