#!/usr/bin/env bash
# Berlin last rail wave IS + first Sturmovik take-off shot (2026-12-02): sets the two data assets headless, then runs
# both unit test suites headless in the DebugGame editor (pass "tests" to skip the data step).
set -u
PROJECT_DIR="/d/UE5Projects/RTS_Survival"
EDITOR="/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
OUT_DIR="$PROJECT_DIR/Saved/BerlinLastTrain"
SCRIPT="$PROJECT_DIR/Source/Tools/BerlinMap/mission/berlin_last_train_and_sturmovik_shot.py"
TEST_MAP="/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall"
COMMON=(-unattended -nullrhi -nosplash -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate
	"-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=$TEST_MAP"
	"-ini:EditorPerProjectUserSettings:[/Script/UnrealEd.EditorLoadingSavingSettings]:bAutoSaveEnable=False")
mkdir -p "$OUT_DIR"

if [ "${1:-}" != "tests" ]; then
	DATA_LOG="$OUT_DIR/data_assets.log"
	MSYS_NO_PATHCONV=1 timeout 900 "$EDITOR" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" \
		-ExecutePythonScript="$(cygpath -m "$SCRIPT")" "${COMMON[@]}" \
		-log -abslog="$(cygpath -m "$DATA_LOG")" >/dev/null 2>&1
	echo "== data assets (exit $?)"
	grep -a "BERLIN_LASTTRAIN" "$DATA_LOG" | sed 's/.*BERLIN_LASTTRAIN/BERLIN_LASTTRAIN/'
fi

TEST_LOG="$OUT_DIR/unit_tests.log"
MSYS_NO_PATHCONV=1 timeout 900 "$EDITOR" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" \
	-ExecCmds="Automation RunTests RTS.Missions.SovietCounterattack.LastWaveTank+RTS.Enemy.RunwaySortie.TakeOffCinematic; Quit" \
	"${COMMON[@]}" -log -abslog="$(cygpath -m "$TEST_LOG")" >/dev/null 2>&1
echo "== unit tests (exit $?)"
grep -a -E "Test Completed|Result=\{|Error: .*(Expected|failed)|LogAutomationController: (Error|Display: (Found|No automation))|BERLIN|cruise" \
	"$TEST_LOG" | grep -v LogPython | head -80
