#!/bin/bash
# special.sh <old|new> <digin|mount|ramp|line of Saved/TrackFleet/deploy_all.txt by its first field> : one existing vehicle map test, headless.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; LOG=$R/Saved/TrackFleet/logs/special_$1_$2.log; rm -f "$LOG"; MAP=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall
case $2 in
  digin) S=(-TankDigInValidate -TankDigInAt=16796,-15808) ;;
  mount) S=(-VehicleModuleMountValidate -VehicleModuleMountAt=16796,-15808) ;;
  ramp) S=(-TrenchRampValidate); MAP=/Game/RTS_Survival/Maps/UnitTests/UT_Nomadics ;;
  *) IFS='|' read -r _ SWITCH UNIT EXTRA < <(grep "^$2|" $R/Saved/TrackFleet/deploy_all.txt | head -1)
     EXTRA=${EXTRA%%\"*}; S=(-$SWITCH -DeployTestUnit=$UNIT.${UNIT##*/}_C $EXTRA) ;;
esac
timeout 540 "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $R/RTS_Survival.uproject $MAP -game -nullrhi \
  -unattended -nosound -nop4 -nosplash -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -benchmark -fps=30 "${S[@]}" -abslog="$LOG" > /dev/null 2>&1
echo "$2 exit $?"; grep -E "RTS_[A-Z_]+ (\S+ )?RESULT|RTS_[A-Z_]+ .*FAIL|Fatal error|Assertion failed" "$LOG" | sed -E 's/^\[[^]]*\]\[ *[0-9]+\]//' | cut -c1-260 | sort -u | head -12
