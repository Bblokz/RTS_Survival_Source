#!/usr/bin/env bash
# Headless map tests of the Soviet airstrike abilities (DebugGame, UT_Nomadics, -nullrhi), one at a time:
# -AircraftStrafeValidate per ability (aircraft spawn, dive, guns fire, bombs/rockets at the pull-out) and the
# tank-buster test's Su-2 variant (NS-37 pods, APCR, kills on a T-34 / KV-1).
set -u
EDITOR="/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
OUT="D:/UE5Projects/RTS_Survival/Saved/RusStrike/tests"
mkdir -p "$OUT"
run() {
	local label="$1"; shift
	MSYS_NO_PATHCONV=1 timeout 900 "$EDITOR" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" \
		/Game/RTS_Survival/Maps/UnitTests/UT_Nomadics -game -unattended -nosound -nullrhi \
		-AircraftTestAnchor=-14909,-9709 "$@" -log -abslog="$OUT/$label.log" >/dev/null 2>&1
	echo "== $label exit $?"
	grep -aE "CHECK FAIL|RESULT|VARIANT|AIRCRAFT_SUMMARY|TARGET_SUMMARY|WEAPONS " "$OUT/$label.log" | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-260 | head -25
}
for spec in "yak3 GA_2xYak3Strafing Yak3" "mig21 GA_2xMiG21RocketStrike MiG21" "su2 GA_2xSu2Bombing Rus_Su2_Aircraft_C"; do
	set -- $spec
	run "strafe_$1" -AircraftStrafeValidate -AircraftStrafeAbility=$2 -AircraftStrafeClassMarker=$3
done
run tankbuster_su2 -Ju87GTankBustersValidate -TankBusterVariant=Su2
