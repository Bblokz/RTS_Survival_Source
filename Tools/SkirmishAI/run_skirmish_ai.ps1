# Run skirmish unit tests, a Soviet versus Strike Division duel, and both factions' economy scenarios.
param(
	[string]$Editor = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe',
	[string]$Project = (Resolve-Path "$PSScriptRoot\..\..\..\RTS_Survival.uproject"),
	[ValidateSet('All', 'Units', 'Duel', 'DuelStrikeTrench', 'DuelForge', 'Economy', 'StrikeEconomy', 'Crane', 'StrikeCrane', 'Trench', 'TrenchCrane', 'TrenchMan', 'ColdMortar', 'AirDropField', 'FuelDepot','HarvesterEscort', 'BaseLayout', 'Outcome', 'OutcomeDefeat', 'React', 'Split', 'Judgement', 'Hunt', 'Perception', 'Abilities', 'Showcase', 'WallTurrets', 'FlameTurrets', 'WallPlatforms', 'ShieldRails', 'ShieldRailPlayer')] [string]$Suite = 'All',
	# Showcase: the skirmish map (short name) whose AI base is pictured, the game speed and the checkpoints (game seconds).
	[string]$ShowcaseMap = 'SK_Domruine',
	[float]$ShowcaseSpeed = 5,
	[string]$ShowcaseTimes = '180,360,600,900,1200',
	[string]$ShowcasePersonality = 'Balanced',
	# Showcase: also picture the AI's wall ring and write it to the checkpoint JSON; WallPush moves one side out once
	# (<game seconds>:<front|left|back|right>:<straights>) to show the sell-and-rebuild.
	[switch]$ShowcaseWalls,
	[switch]$ShowcaseTurretsOnly,
	[switch]$ShowcaseBaseRing,
	# Showcase: the Soviet AI plays the Director of Shield (Rails).
	[switch]$ShowcaseRails,
	# ShieldRailPlayer: take pictures of the menu and the placing into this folder (needs the graphics card).
	[string]$RailShots = '',
	# ShieldRailPlayer: only the heavy guns that wait for their ammunition car.
	[switch]$RailGuns,
	# ShieldRailPlayer: only the two bays on the HQ and the soldiers in its hatch; with -RailBaysPlaceholder the bays may be without works.
	[switch]$RailBays,
	[switch]$RailBaysPlaceholder,
	# ShieldRailPlayer: only the Gun Works and the Guards House: they train, their machines run, they leave wrecks.
	[switch]$RailWorks,
	# ShieldRailPlayer: only the tier 2 building and the train that brings its goods from the edge of the map.
	[switch]$RailSupply,
	# ShieldRailPlayer: units that may be missing in the spawn list, for example 'Train_Tank_ZiS42+Train_Tank_M17'.
	[string]$RailMayMissUnits = '',
	# Sound is worked out but not played aloud, so a test can ask whether a sound runs.
	[switch]$SilentAudio,
	[string]$ShowcaseWallPush = '',
	[string]$WallPlatformDesigns = '',
	[string]$WallPlatformDifficulty = 'Brutal',
	# WallPlatforms: also kill a platform mid-build and a wall under a built platform (-SkirmishTestWallPlatformDeaths).
	[switch]$WallPlatformDeaths,
	# Showcase: buildings closer than this (cm) share a ring; lower it to make the AI wall groups as annexes.
	[string]$ShowcaseWallGroupGap = '',
	# React: the skirmish map (short name) the lobby-path match is played on.
	[string]$ReactMap = 'SK_Domruine',
	# ShieldRails: the skirmish map (short name), and how many buildings have to stand on the rail base.
	[string]$RailMap = 'SK_Domruine',
	[int]$RailLeast = 6,
	# A building type that may stay unbuilt: no Soviet AI finds room for its refinery (43) at its start on SK_Domruine.
	[int]$RailMayMiss = -1,
	# BaseLayout: the profile of the RTS_ToCopySmall fixture AI, or the map to lay out with its placed controllers.
	[string]$LayoutProfile = 'Balanced',
	[string]$LayoutMap = '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall',
	# BaseLayout: report the issues but exit 0 (baseline runs).
	[switch]$LayoutMeasure,
	# BaseLayout: add a hostile rival skirmish AI (fixture) or put the placed AIs on separate teams.
	[switch]$LayoutRival,
	# BaseLayout: run the planner without its attack-route planning (A/B baseline).
	[switch]$LayoutRoutesOff,
	# BaseLayout: open a visible game window instead of a headless run, keep it open after the measurement, and return
	# at once. -LayoutSpeed sets the game speed (1 = real time; the measured run uses 4).
	[switch]$LayoutWatch,
	[float]$LayoutSpeed = 4
)
$ErrorActionPreference = 'Stop'
$Root = Join-Path (Split-Path $Project) ('Saved\SkirmishAI\' + (Get-Date -Format 'yyyyMMdd_HHmmss'))
New-Item -ItemType Directory -Force $Root | Out-Null
Write-Output "Results directory $Root"

function Invoke-SkirmishTest($Name, $LaunchArgs, $Map = '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall') {
	$Log = Join-Path $Root "$Name.log"
	$Arguments = @("`"$Project`"", $Map, '-unattended',
		$(if ($SilentAudio) { '-deterministicaudio' } else { '-nosound' }), '-nop4', '-DisablePlugins=Fab,BpGeneratorUltimate', "`"-abslog=$Log`"") + $LaunchArgs
	$Process = Start-Process $Editor -ArgumentList $Arguments -PassThru -WindowStyle Hidden
	if (-not $Process.WaitForExit(900000)) {
		$Process.Kill()
		throw "$Name timed out. See $Log"
	}
	if ($Process.ExitCode -ne 0) { throw "$Name failed with exit code $($Process.ExitCode). See $Log" }
	return $Log
}

if ($Suite -in @('Units','All')) {
	$Log = Invoke-SkirmishTest 'units' @('-nullrhi', '"-ExecCmds=Automation RunTests RTS.Skirmish"',
		'"-TestExit=Automation Test Queue Empty"', "`"-ReportExportPath=$Root\automation`"")
	$Report = Get-Content -Raw (Join-Path $Root 'automation\index.json') | ConvertFrom-Json
	$PassedCount = @($Report.tests | Where-Object { $_.state -eq "Success" }).Count
	if ($PassedCount -lt 1 -or $Report.failed -ne 0 -or $Report.notRun -gt 0) { throw "Unit test failure. See $Log" }
	Write-Output "Unit tests passed $PassedCount"
}
if ($Suite -in @('Duel','All')) {
	$Log = Invoke-SkirmishTest 'duel' @('-game', '-SkirmishDuel', '-RenderOffscreen', '-windowed', '-ResX=640', '-ResY=360')
	$Result = Select-String -Path $Log -Pattern 'RTS_SKIRMISH_DUEL RESULT PASS'
	if (-not $Result) { throw "Duel did not meet its gameplay assertions. See $Log" }
	Select-String -Path $Log -Pattern 'RTS_SKIRMISH_DUEL' | ForEach-Object { $_.Line }
}

# The duel again, with building points to spare for the Strike Division: it must dig its trench line and set a position.
if ($Suite -in @('DuelStrikeTrench','All')) {
	$Log = Invoke-SkirmishTest 'duel-strike-trench' @('-game', '-SkirmishDuel', '-SkirmishDuelStrikeTrench', '-RenderOffscreen', '-windowed', '-ResX=640', '-ResY=360')
	$Result = Select-String -Path $Log -Pattern 'RTS_SKIRMISH_DUEL RESULT PASS'
	if (-not $Result) { throw "Strike trench duel did not meet its gameplay assertions. See $Log" }
	Select-String -Path $Log -Pattern 'RTS_SKIRMISH_DUEL (strike_trench|RESULT)|SKIRMISH_STRIKE_TRENCH|ENEMY_TRENCH_POSITION' | ForEach-Object { $_.Line }
}

# The duel with the Soviet side under the Director of Forge: it must spawn Forge classes and never their base classes.
if ($Suite -in @('DuelForge','All')) {
	$Log = Invoke-SkirmishTest 'duel-forge' @('-game', '-SkirmishDuel', '-SkirmishDuelForge', '-RenderOffscreen', '-windowed', '-ResX=640', '-ResY=360')
	$Result = Select-String -Path $Log -Pattern 'RTS_SKIRMISH_DUEL RESULT PASS'
	if (-not $Result) { throw "Forge duel did not meet its gameplay assertions. See $Log" }
	Select-String -Path $Log -Pattern 'RTS_SKIRMISH_DUEL (forge|RESULT)|RTS_ENEMY_DIRECTOR' | ForEach-Object { $_.Line }
}

if ($Suite -in @('Economy','All')) {
	$Log = Invoke-SkirmishTest 'economy' @('-game', '-SkirmishEconomy', '-nullrhi')
	$Result = Select-String -Path $Log -Pattern 'RTS_SKIRMISH_ECONOMY RESULT PASS'
	if (-not $Result) { throw "Economy scenario did not meet its gameplay assertions. See $Log" }
	Write-Output $Result.Line
}

if ($Suite -in @('StrikeEconomy','All')) {
	$Log = Invoke-SkirmishTest 'strike-economy' @('-game', '-SkirmishStrikeEconomy', '-nullrhi')
	$Result = Select-String -Path $Log -Pattern 'RTS_SKIRMISH_ECONOMY RESULT PASS'
	if (-not $Result) { throw "Strike economy scenario did not meet its gameplay assertions. See $Log" }
	Write-Output $Result.Line
}

if ($Suite -in @('Crane','All')) {
	$Log = Invoke-SkirmishTest 'crane' @('-game', '-SkirmishCrane', '-nullrhi')
	$Result = Select-String -Path $Log -Pattern 'RTS_SKIRMISH_ECONOMY RESULT PASS'
	if (-not $Result) { throw "Crane scenario did not meet its gameplay assertions. See $Log" }
	Select-String -Path $Log -Pattern 'RTS_SKIRMISH_ECONOMY crane|SKIRMISH_CRANE_QUEUE_START' | Select-Object -Last 6 | ForEach-Object { $_.Line }
	Write-Output $Result.Line
}

if ($Suite -in @('StrikeCrane','All')) {
	$Log = Invoke-SkirmishTest 'strikecrane' @('-game', '-SkirmishStrikeCrane', '-nullrhi')
	$Result = Select-String -Path $Log -Pattern 'RTS_SKIRMISH_ECONOMY RESULT PASS'
	if (-not $Result) { throw "Strike crane scenario did not meet its gameplay assertions. See $Log" }
	Select-String -Path $Log -Pattern 'RTS_SKIRMISH_ECONOMY strike_crane|SKIRMISH_STRIKE_CRANE' | Select-Object -Last 6 | ForEach-Object { $_.Line }
	Write-Output $Result.Line
}

if ($Suite -in @('Trench','All')) {
	$Log = Invoke-SkirmishTest 'trench' @('-game', '-SkirmishTrench', '-nullrhi')
	$Result = Select-String -Path $Log -Pattern 'RTS_SKIRMISH_TRENCH RESULT PASS'
	if (-not $Result) { throw "Trench scenario did not meet its gameplay assertions. See $Log" }
	Select-String -Path $Log -Pattern 'SKIRMISH_DEFENSE_|RTS_SKIRMISH_TRENCH' | Select-Object -Last 14 | ForEach-Object { $_.Line }
}

# A Defensive Soviet AI with its construction crane: the crane's outer trench lines get dug and its queue builds a bunker.
if ($Suite -in @('TrenchCrane','All')) {
	$Log = Invoke-SkirmishTest 'trenchcrane' @('-game', '-SkirmishTrenchCrane', '-nullrhi')
	$Result = Select-String -Path $Log -Pattern 'RTS_SKIRMISH_TRENCH RESULT PASS'
	if (-not $Result) { throw "Trench crane scenario did not meet its gameplay assertions. See $Log" }
	Select-String -Path $Log -Pattern 'SKIRMISH_DEFENSE_LINE_CRANE|SKIRMISH_CRANE_QUEUE_START|RTS_SKIRMISH_TRENCH' |
		Select-Object -Last 14 | ForEach-Object { $_.Line }
}

# After the Trench objectives: an attacker no trench spot reaches gets attack-moves and no trench order; an attacker in
# front of the dug line (of its trench gun when the AI set one) gets an AI squad into the trench, which holds there 30 s.
# Not part of 'All': it plays on after the lines are dug.
if ($Suite -eq 'TrenchMan') {
	$Log = Invoke-SkirmishTest 'trenchman' @('-game', '-SkirmishTrenchMan', '-nullrhi')
	Select-String -Path $Log -Pattern 'RTS_SKIRMISH_TRENCHMAN|RTS_SKIRMISH_BASE_DEFENSE|ENEMY_TRENCH_POSITION|RTS_SKIRMISH_TRENCH RESULT' |
		Select-Object -Last 40 | ForEach-Object { $_.Line }
	$Result = Select-String -Path $Log -Pattern 'RTS_SKIRMISH_TRENCH RESULT PASS'
	if (-not $Result) { throw "Trench manning scenario did not meet its gameplay assertions. See $Log" }
}

# The Soviet AI builds its Cold Mortar; the mortar strikes a player defense, and falls silent once destroyed.
# Not part of 'All': it needs the Cold Mortar assets (Source/Tools/ColdMortar) and shortens the strike times.
if ($Suite -eq 'ColdMortar') {
	$Ini = '-ini:Game:[/Script/RTS_Survival.FreezeStrikeSettings]:'
	$Log = Invoke-SkirmishTest 'coldmortar' @('-game', '-SkirmishColdMortar', '-nullrhi',
		"${Ini}SkirmishMortarFirstStrikeDelaySeconds=10", "${Ini}SkirmishMortarSecondsBetweenStrikes=15",
		"${Ini}SkirmishMortarStrikeTimeJitterSeconds=0")
	Select-String -Path $Log -Pattern 'RTS_SKIRMISH_COLDMORTAR|RTS_SKIRMISH_ECONOMY cold_mortar|RTS_FREEZESTRIKE structures' | Select-Object -Last 14 | ForEach-Object { $_.Line }
	$Result = Select-String -Path $Log -Pattern 'RTS_SKIRMISH_ECONOMY RESULT PASS'
	if (-not $Result) { throw "Cold Mortar scenario did not meet its gameplay assertions. See $Log" }
	$Frozen = Select-String -Path $Log -Pattern 'RTS_FREEZESTRIKE structures inStrike=[1-9]\d* defensesFrozen=[1-9]\d* damaged=[1-9]'
	if (-not $Frozen) { throw "The strike did not freeze and damage the player defense. See $Log" }
	Write-Output $Result.Line
}

# The Soviet AI builds its fuel depot after its refinery; no crane before it stands; a truck from the map edge behind
# the base, kept out of the AI's pools, is unloaded for training points and goes home. Not part of 'All': it needs
# Rus_BXP_FuelDepot (Source/Tools/FuelDelivery/build_skirmish_fuel_depot_bp.py).
if ($Suite -eq 'FuelDepot') {
	$Log = Invoke-SkirmishTest 'fueldepot' @('-game', '-SkirmishFuelDepot', '-nullrhi')
	Select-String -Path $Log -Pattern 'RTS_SKIRMISH_FUELDEPOT|SKIRMISH_FUEL_DEPOT|FUEL_DELIVERY|SKIRMISH_CONSTRUCTION_TYPE_MISMATCH' | Select-Object -Last 24 | ForEach-Object { $_.Line }
	$Result = Select-String -Path $Log -Pattern 'RTS_SKIRMISH_FUELDEPOT RESULT PASS'
	if (-not $Result) { throw "Fuel depot scenario did not meet its gameplay assertions. See $Log" }
}

# The Soviet AI builds its air drop field; the field gets paratroopers and a vehicle on chains, one aircraft each,
# landed units leave the pad, and no drop starts once the field is destroyed (the test shortens the interval).
# Not part of 'All': it needs the field's assets (Source/Tools/AirDropField).
if ($Suite -eq 'AirDropField') {
	$Log = Invoke-SkirmishTest 'airdropfield' @('-game', '-SkirmishAirDropField', '-nullrhi')
	Select-String -Path $Log -Pattern 'RTS_SKIRMISH_AIRDROPFIELD|RTS_AIRDROPFIELD' | Select-Object -Last 24 | ForEach-Object { $_.Line }
	$Result = Select-String -Path $Log -Pattern 'RTS_SKIRMISH_AIRDROPFIELD RESULT PASS'
	if (-not $Result) { throw "Air drop field scenario did not meet its gameplay assertions. See $Log" }
	Write-Output $Result.Line
}

# A Soviet AI harvester gets one escort dropped beside it from the difficulty's list; the escort follows it, is replaced
# after it is killed, and joins the army once the harvester is killed. Needs DA_SkirmishHarvesterEscorts
# (Source/Tools/SkirmishAI/HarvesterEscort).
if ($Suite -in @('HarvesterEscort','All')) {
	$Log = Invoke-SkirmishTest 'harvesterescort' @('-game', '-SkirmishHarvesterEscort', '-nullrhi')
	Select-String -Path $Log -Pattern 'RTS_SKIRMISH_HARVESTER_ESCORT|SKIRMISH_HARVESTER_ESCORT' | Select-Object -Last 30 | ForEach-Object { $_.Line }
	$Result = Select-String -Path $Log -Pattern 'RTS_SKIRMISH_HARVESTER_ESCORT RESULT PASS'
	if (-not $Result) { throw "Harvester escort scenario did not meet its gameplay assertions. See $Log" }
	Write-Output $Result.Line
}

# Skirmish win/loss: a human HQ and two AIs judged by USkirmishOutcomeSubsystem. Outcome: the Soviet AI loses its
# production (knockout, controller removed, leftovers self-destruct, nothing rebuilt), then the Strike Division does
# (exactly one victory). OutcomeDefeat: the Soviet AI is the human's ally and the human HQ dies (one defeat).
if ($Suite -in @('Outcome','All')) {
	$Log = Invoke-SkirmishTest 'outcome' @('-game', '-SkirmishOutcome', '-RenderOffscreen', '-windowed', '-ResX=640', '-ResY=360')
	Select-String -Path $Log -Pattern 'RTS_SKIRMISH_OUTCOME' | ForEach-Object { $_.Line }
	if (-not (Select-String -Path $Log -Pattern 'RTS_SKIRMISH_OUTCOME_TEST RESULT PASS')) { throw "Outcome scenario failed. See $Log" }
}
if ($Suite -in @('OutcomeDefeat','All')) {
	$Log = Invoke-SkirmishTest 'outcome-defeat' @('-game', '-SkirmishOutcome', '-SkirmishOutcomeDefeat', '-RenderOffscreen', '-windowed', '-ResX=640', '-ResY=360')
	Select-String -Path $Log -Pattern 'RTS_SKIRMISH_OUTCOME' | ForEach-Object { $_.Line }
	if (-not (Select-String -Path $Log -Pattern 'RTS_SKIRMISH_OUTCOME_TEST RESULT PASS')) { throw "Outcome defeat scenario failed. See $Log" }
}

# The AI builds its whole base with points to spare; the layout is measured against the world (overlaps, exit lanes and
# paths out, harvest lanes, approach roads, defense facing, build order) and written to Saved/SkirmishAI/BaseLayout as
# JSON, which plot_base_layout.py draws. -LayoutMap picks another map: its placed skirmish controllers are laid out.
if ($Suite -eq 'BaseLayout') {
	$LayoutArgs = @('-game', '-SkirmishBaseLayout', '-nullrhi', "-SkirmishBaseLayoutProfile=$LayoutProfile",
		"-SkirmishBaseLayoutOut=$Root", '"-LogCmds=LogSkirmishConstruction Log"')
	if ($LayoutMeasure) { $LayoutArgs += '-SkirmishBaseLayoutMeasure' }
	if ($LayoutRival) { $LayoutArgs += '-SkirmishBaseLayoutRival' }
	if ($LayoutRoutesOff) { $LayoutArgs += '-SkirmishRoutePlanningOff' }
	$LayoutArgs += "-SkirmishBaseLayoutSpeed=$LayoutSpeed"
	$LayoutName = 'baselayout-' + (Split-Path $LayoutMap -Leaf) + '-' + $LayoutProfile + $(if ($LayoutRival) { '-rival' } else { '' }) + $(if ($LayoutRoutesOff) { '-routesoff' } else { '' })
	if ($LayoutWatch) {
		# The windowed (non -Cmd) editor runs the game with rendering and sound; nothing waits for it to quit.
		$WatchEditor = $Editor -replace '-Cmd\.exe$', '.exe'
		$WatchArgs = @("`"$Project`"", $LayoutMap, '-nop4', '-DisablePlugins=Fab,BpGeneratorUltimate', '-windowed', '-ResX=1600', '-ResY=900',
			"`"-abslog=$(Join-Path $Root "$LayoutName-watch.log")`"", '-SkirmishBaseLayoutWatch') + ($LayoutArgs | Where-Object { $_ -ne '-nullrhi' })
		Start-Process $WatchEditor -ArgumentList $WatchArgs | Out-Null
		Write-Output "Watch window started at speed $LayoutSpeed. It measures once the base settles and keeps running; results in $Root"
		return
	}
	$Log = Invoke-SkirmishTest $LayoutName $LayoutArgs $LayoutMap
	Select-String -Path $Log -Pattern 'RTS_SKIRMISH_LAYOUT (P\d|json|RESULT)|SKIRMISH_CONSTRUCTION_PLACEMENT_FAILED' | ForEach-Object { $_.Line }
	Get-ChildItem $Root -Filter '*.json' | ForEach-Object { python "$PSScriptRoot\BaseLayout\plot_base_layout.py" $_.FullName }
	$Result = Select-String -Path $Log -Pattern 'RTS_SKIRMISH_LAYOUT RESULT PASS'
	if (-not $Result -and -not $LayoutMeasure) { throw "Base layout has issues. See $Log" }
}

# A Soviet AI hostile to the human builds its base (no anti-air while nothing attacks it); air strike abilities aimed
# at the base then raise its anti-air need, an anti-air position is queued and stands, and after the strikes stop the
# need decays and a destroyed position is not rebuilt (USkirmishPerceptionComponent).
if ($Suite -in @('Perception','All')) {
	$Log = Invoke-SkirmishTest 'perception' @('-game', '-SkirmishPerception', '-nullrhi')
	Select-String -Path $Log -Pattern 'RTS_SKIRMISH_PERCEPTION_TEST|RTS_SKIRMISH_PERCEPTION player=\d+ (need|reaction|training)' | Select-Object -Last 40 | ForEach-Object { $_.Line }
	$Result = Select-String -Path $Log -Pattern 'RTS_SKIRMISH_PERCEPTION_TEST RESULT PASS'
	if (-not $Result) { throw "Perception scenario did not meet its gameplay assertions. See $Log" }
	Write-Output $Result.Line
}

# A Soviet skirmish AI on Normal draws its global ability loadout (3 slots), flies its recon from minute 4 with aircraft
# that belong to it, sends nothing before a slot unlocks, never strikes the human's base and sees the human through the
# recon (USkirmishAbilityLoadoutComponent).
if ($Suite -in @('Abilities','All')) {
	$Log = Invoke-SkirmishTest 'abilities' @('-game', '-SkirmishAbilities', '-SkirmishDifficulty=Normal', '-SkirmishAbilitySeed=7', '-nullrhi')
	Select-String -Path $Log -Pattern 'RTS_SKIRMISH_ABILITY_TEST|RTS_SKIRMISH_ABILITY(_LOADOUT)? player=|structure_seen' | Select-Object -Last 50 | ForEach-Object { $_.Line }
	$Result = Select-String -Path $Log -Pattern 'RTS_SKIRMISH_ABILITY_TEST RESULT PASS'
	if (-not $Result) { throw "Abilities scenario did not meet its gameplay assertions. See $Log" }
	Write-Output $Result.Line
}

# A lobby-path match on a real skirmish map: the AI controller is its player's registered controller, trained units reach
# its pool and it keeps attacking, units near its base defend it against tanks dropped beside it, and a free unit takes
# a supply point. Not part of 'All': it plays the map for several minutes with rendering.
# Split: the React match with a second human building group and every wave forced to split when it can.
# Judgement: the React match with a guarded human HQ and a human harvester; the AI must hold a wave for strength, call a
# beaten wave home and raid the harvester with light vehicles (every wave rolls a raid).
if ($Suite -in @('React','Split','Judgement')) {
	$ReactPattern = 'RTS_SKIRMISH_REACT_TEST|RTS_SKIRMISH_BASE_DEFENSE|RTS_SKIRMISH_SUPPLY|RTS_SKIRMISH_ATTACK|RTS_SKIRMISH_JUDGEMENT|Two enemy controllers'
	$ReactName = "$($Suite.ToLower())-$ReactMap"
	$ReactArgs = @('-game', '-SkirmishReact', "-SkirmishReactMap=$ReactMap", '-RenderOffscreen', '-windowed', '-ResX=640', '-ResY=360')
	if ($Suite -eq 'Split') { $ReactArgs += @('-SkirmishReactSplit', '-SkirmishForceSplitAttacks') }
	if ($Suite -eq 'Judgement') { $ReactArgs += @('-SkirmishReactJudgement', '-SkirmishForceRaids') }
	$Log = Join-Path $Root "$ReactName.log"
	# The test exits non-zero on a failed check: its lines are printed either way.
	try {
		Invoke-SkirmishTest $ReactName $ReactArgs "/Game/RTS_Survival/Maps/Skirmish/$ReactMap" | Out-Null
	} catch {
		Write-Output "$_"
	}
	if (Test-Path $Log) { Select-String -Path $Log -Pattern $ReactPattern | Select-Object -Last 70 | ForEach-Object { $_.Line -replace '^\[[^\]]*\]\[[ \d]*\]LogTemp: Display: ', '' } }
	if (-not (Select-String -Path $Log -Pattern 'RTS_SKIRMISH_REACT_TEST RESULT PASS')) { throw "React scenario failed. See $Log" }
}

# The older lobby-path check on the same map: the AI's units leave its base and go looking for the human start.
if ($Suite -eq 'Hunt') {
	$Log = Join-Path $Root "hunt-$ReactMap.log"
	try {
		Invoke-SkirmishTest "hunt-$ReactMap" @('-game', '-SkirmishHunt', "-SkirmishHuntMap=$ReactMap", '-RenderOffscreen', '-windowed', '-ResX=640', '-ResY=360') "/Game/RTS_Survival/Maps/Skirmish/$ReactMap" | Out-Null
	} catch {
		Write-Output "$_"
	}
	if (Test-Path $Log) { Select-String -Path $Log -Pattern 'RTS_SKIRMISH_HUNT_TEST|Two enemy controllers' | Select-Object -Last 30 | ForEach-Object { $_.Line -replace '^\[[^\]]*\]\[[ \d]*\]LogTemp: Display: ', '' } }
	if (-not (Select-String -Path $Log -Pattern 'RTS_SKIRMISH_HUNT_TEST RESULT PASS')) { throw "Hunt scenario failed. See $Log" }
}

# Exercise actual AI purchases and automatic engagement before damaging the mount and its support.
if ($Suite -in @('WallTurrets', 'FlameTurrets')) {
	$TurretArgs = @('-SkirmishTestWallTurrets')
	if ($Suite -eq 'FlameTurrets') { $TurretArgs += '-SkirmishTestFlameTurrets' }
	$Log = Invoke-SkirmishTest 'wall-turrets' ($TurretArgs + @('-game', '-RenderOffscreen', '-windowed', '-ResX=960', '-ResY=540',
		'-SkirmishBaseShowcase',
		"-SkirmishShowcaseMap=$ShowcaseMap", '-SkirmishShowcaseSpeed=16',
		"-SkirmishShowcasePersonality=$ShowcasePersonality")) "/Game/RTS_Survival/Maps/Skirmish/$ShowcaseMap"
	Select-String -Path $Log -Pattern 'WALL_PROBE|WALL_TURRET_|RTS_SKIRMISH_SHOWCASE RESULT' | ForEach-Object { $_.Line }
	if (-not (Select-String -Path $Log -Pattern 'RTS_SKIRMISH_SHOWCASE RESULT PASS reason=wall turret') -or
		(Select-String -Path $Log -Pattern 'WALL_TURRET_FAILED|GameUnitManager not set in ActorObjectsMaster')) {
		throw "Wall turret test failed. See $Log"
	}
}

# Wall gun platforms (Rus_BXP_WallPlatform_A..E): the lobby AI may only buy platforms for its wall mounts
# (-SkirmishTestWallPlatforms[=letters]); it must start and finish at least one on a standing straight. Wall pictures at
# the checkpoints show them. -WallPlatformDesigns 'C' limits the designs; the AI plays -WallPlatformDifficulty (Brutal).
if ($Suite -eq 'WallPlatforms') {
	$PlatformOut = Join-Path $Root "wall-platforms-$ShowcaseMap"
	$PlatformFlag = if ($WallPlatformDesigns) { "-SkirmishTestWallPlatforms=$WallPlatformDesigns" } else { '-SkirmishTestWallPlatforms' }
	try {
		Invoke-SkirmishTest "wall-platforms-$ShowcaseMap" (@('-game', $PlatformFlag, "-SkirmishDifficulty=$WallPlatformDifficulty", '-SkirmishBaseShowcase', '-SkirmishShowcaseWalls',
			"-SkirmishShowcaseMap=$ShowcaseMap", "-SkirmishShowcaseSpeed=$ShowcaseSpeed", "-SkirmishShowcaseTimes=$ShowcaseTimes",
			"-SkirmishShowcasePersonality=$ShowcasePersonality", "`"-SkirmishShowcaseOut=$PlatformOut`"",
			'-RenderOffscreen', '-windowed', '-ResX=1600', '-ResY=900') + $(if ($WallPlatformDeaths) { @('-SkirmishTestWallPlatformDeaths') } else { @() })) "/Game/RTS_Survival/Maps/Skirmish/$ShowcaseMap" | Out-Null
	} catch {
		Write-Output "$_"
	}
	$Log = Join-Path $Root "wall-platforms-$ShowcaseMap.log"
	if ($WallPlatformDeaths -and -not (Select-String -Path $Log -Pattern 'RTS_SKIRMISH_SHOWCASE RESULT PASS')) {
		throw "Wall platform death test failed. See $Log"
	}
	Select-String -Path $Log -Pattern 'WALL_PLATFORM|RTS_SKIRMISH_SHOWCASE RESULT' | ForEach-Object { $_.Line -replace '^\[[^\]]*\]\[[ \d]*\]LogTemp: (Display|Warning): ', '' }
	if (-not (Select-String -Path $Log -Pattern 'WALL_PLATFORM_DONE') -or (Select-String -Path $Log -Pattern 'WALL_PLATFORM_FAILED')) {
		throw "Wall platform test failed. See $Log"
	}
	Write-Output "Pictures in $PlatformOut"
}

# Showcase: pictures of the AI base as it grows on a real map (top-down, four sides, front; map overview at the end).
# A map with a lobby definition is played through the lobby setup, one without runs with its placed AI controllers.
if ($Suite -eq 'Showcase') {
	$ShowcaseOut = Join-Path $Root "showcase-$ShowcaseMap"
	$Log = Join-Path $Root "showcase-$ShowcaseMap.log"
	try {
		$ShowcaseArgs = @('-game', '-SkirmishBaseShowcase', "-SkirmishShowcaseMap=$ShowcaseMap",
			"-SkirmishShowcaseSpeed=$ShowcaseSpeed", "-SkirmishShowcaseTimes=$ShowcaseTimes",
			"-SkirmishShowcasePersonality=$ShowcasePersonality", "`"-SkirmishShowcaseOut=$ShowcaseOut`"",
			'-RenderOffscreen', '-windowed', '-ResX=1600', '-ResY=900')
		if ($ShowcaseRails) { $ShowcaseArgs += '-SkirmishShowcaseRails' }
		if ($ShowcaseBaseRing) { $ShowcaseArgs += '-SkirmishWallBaseRing' }
		if ($ShowcaseTurretsOnly) { $ShowcaseArgs += '-SkirmishTurretPicturesOnly' }
		if ($ShowcaseWalls -or $ShowcaseTurretsOnly) { $ShowcaseArgs += '-SkirmishShowcaseWalls' }
		if ($ShowcaseWallPush) { $ShowcaseArgs += "-SkirmishShowcaseWallPush=$ShowcaseWallPush" }
		if ($ShowcaseWallGroupGap) { $ShowcaseArgs += "-SkirmishWallGroupGap=$ShowcaseWallGroupGap" }
		Invoke-SkirmishTest "showcase-$ShowcaseMap" $ShowcaseArgs "/Game/RTS_Survival/Maps/Skirmish/$ShowcaseMap" | Out-Null
	} catch {
		Write-Output "$_"
	}
	if (Test-Path $Log) { Select-String -Path $Log -Pattern 'RTS_SKIRMISH_SHOWCASE' | Where-Object { $_.Line -notmatch ' picture ' } | ForEach-Object { $_.Line -replace '^\[[^\]]*\]\[[ \d]*\]LogTemp: Display: ', '' } }
	if (-not (Select-String -Path $Log -Pattern 'RTS_SKIRMISH_SHOWCASE RESULT PASS')) { throw "Showcase failed. See $Log" }
	Write-Output "Pictures in $ShowcaseOut"
}

# A lobby match against the Director of Shield (Rails): its build order goes up on the rail base, a shelled link switches
# a building off, and the AI repairs it.
# A player who picked Shield (Rails) in the lobby: menu, placement, training, gun car, track, repair and sale.
if ($Suite -eq 'ShieldRailPlayer') {
	$Log = Join-Path $Root "shieldrailplayer-$RailMap.log"
	try {
		Invoke-SkirmishTest "shieldrailplayer-$RailMap" (@('-game', '-ShieldRailPlayer', "-SkirmishRailMap=$RailMap") + $(if ($RailGuns) { @('-ShieldRailGuns') } else { @() }) + $(if ($RailBays) { @('-ShieldRailBays') } else { @() }) + $(if ($RailBaysPlaceholder) { @('-ShieldRailBaysPlaceholder') } else { @() }) + $(if ($RailWorks) { @('-ShieldRailWorks') } else { @() }) + $(if ($RailSupply) { @('-ShieldRailSupply') } else { @() }) + $(if ($RailMayMissUnits) { @("-ShieldRailMayMissUnits=$RailMayMissUnits") } else { @() }) + $(if ($RailShots) { @("-ShieldRailPlayerShots=$RailShots", '-RenderOffscreen', '-windowed', '-ForceRes', '-ResX=1920', '-ResY=1080') } else { @('-nullrhi') })) "/Game/RTS_Survival/Maps/Skirmish/$RailMap" | Out-Null
	} catch {
		Write-Output "$_"
	}
	if (Test-Path $Log) { Select-String -Path $Log -Pattern 'RTS_SHIELD_RAIL_PLAYER|SHIELD_RAIL_' | Select-Object -Last 60 | ForEach-Object { $_.Line -replace '^\[[^\]]*\]\[[ \d]*\]', '' } }
	if (-not (Select-String -Path $Log -Pattern 'RTS_SHIELD_RAIL_PLAYER RESULT PASS')) { throw "Rail player scenario failed. See $Log" }
}
if ($Suite -eq 'ShieldRails') {
	$Log = Join-Path $Root "shieldrails-$RailMap.log"
	try {
		Invoke-SkirmishTest "shieldrails-$RailMap" (@('-game', '-SkirmishShieldRails', "-SkirmishRailMap=$RailMap", "-SkirmishRailLeast=$RailLeast", "-SkirmishRailMayMiss=$RailMayMiss", '-LogCmds="LogSkirmishShieldRail Verbose"', '-nullrhi') + $(if ($RailBaysPlaceholder) { @('-ShieldRailBaysPlaceholder') } else { @() })) "/Game/RTS_Survival/Maps/Skirmish/$RailMap" | Out-Null
	} catch {
		Write-Output "$_"
	}
	if (Test-Path $Log) { Select-String -Path $Log -Pattern 'RTS_SKIRMISH_RAILS|SKIRMISH_RAIL_|SHIELD_RAIL_' | Select-Object -Last 90 | ForEach-Object { $_.Line -replace '^\[[^\]]*\]\[[ \d]*\]', '' } }
	if (-not (Select-String -Path $Log -Pattern 'RTS_SKIRMISH_RAILS RESULT PASS')) { throw "Rail scenario failed. See $Log" }
}
