# Single-player mission checks: runs the existing headless validators that cover the mission take-over code, the
# mission end screen, the camera and reinforcements owned by player 1, one after another, in the Development editor's
# game mode. Each check gets its own log; the result lines and the ReportError texts of each are collected into
# Saved/SinglePlayerBaseline/<Label>/checks/<check>/results.txt and errors.txt, so two labels can be compared with
# compare_sp_mission_checks.py.
# Usage: powershell -File run_sp_mission_checks.ps1 -Label before_phase1_checks [-Only takeover] [-Parallel 3]
# -Parallel N runs up to N checks at the same time (default 1). A check on a mission map counts as two, so two
# large maps never load together. Checks marked Alone = $true gave other results under load (2026-12-17: time
# limits in barbed_wire and ability_area, a flipped bxp_redeploy result, a Niagara crash in field_defense) and
# always run with nothing beside them. A crash in a parallel run is a finding, never something a rerun clears.
param(
	[Parameter(Mandatory = $true)][string]$Label,
	[string[]]$Only = @(),
	[int]$TimeoutMinutes = 15,
	[int]$Parallel = 1,
	[string]$Editor = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
)

$Project = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject'
$OutRoot = "D:\UE5Projects\RTS_Survival\Saved\SinglePlayerBaseline\$Label\checks"
$SmallMap = '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall'

# Name, map, switches, pattern of the lines that carry the verdict.
$Checks = @(
	@{ Name = 'takeover'; Map = $SmallMap; Flags = @('-InfoTakeoverValidate'); Pattern = 'TAKEOVER done|TAKEOVER.*FAIL|failures' },
	@{ Name = 'camera_takeover'; Map = $SmallMap; Flags = @('-CameraControlsTakeoverValidate'); Pattern = 'TAKEOVER done|TAKEOVER.*FAIL|failures' },
	@{ Name = 'debrief_victory'; Map = $SmallMap; Flags = @('-MissionDebriefValidate'); Pattern = 'MISSION_DEBRIEF (stage|buttons|FAIL|done|PASS)' },
	@{ Name = 'debrief_defeat'; Map = $SmallMap; Flags = @('-MissionDebriefValidate', '-MissionDebriefDefeat'); Pattern = 'MISSION_DEBRIEF (stage|buttons|FAIL|done|PASS)' },
	@{ Name = 'camera_follow'; Map = $SmallMap; Flags = @('-CameraTerrainFollowValidate'); Pattern = 'RTS_CAMERA_FOLLOW_TEST (PASS|FAIL|SUMMARY)' },
	@{ Name = 'player_input'; Map = $SmallMap; Flags = @('-PlayerInputValidate', '-RTSLogPlayerCommands'); Pattern = 'RTS_PLAYER_INPUT_TEST (CHECK|RESULT|NOTE)|RTS_PLAYER_COMMAND ' },
	@{ Name = 'host_visibility'; Map = $SmallMap; Flags = @('-HostVisibilityGridValidate'); Pattern = 'RTS_HOST_VIS_TEST (CHECK|RESULT|SETUP)' },
	# Placement, expansion, ability and sell flows through the player's own input functions, with the command log on.
	@{ Name = 'field_defense'; Alone = $true; Map = '/Game/RTS_Survival/Maps/UnitTests/UT_Nomadics'; Flags = @('-FieldDefenseValidate', '-RTSLogPlayerCommands'); Pattern = 'RTS_FIELD_DEFENSE_TEST (CHECK|RESULT|SUMMARY|FAIL)|RTS_PLAYER_COMMAND ' },
	@{ Name = 'trench'; Map = '/Game/RTS_Survival/Maps/UnitTests/UT_Nomadics'; Flags = @('-FieldDefenseValidateTrench', '-RTSLogPlayerCommands'); Pattern = 'RTS_FIELD_DEFENSE_TEST (CHECK|RESULT|SUMMARY|FAIL)|RTS_PLAYER_COMMAND ' },
	@{ Name = 'barbed_wire'; Alone = $true; Map = '/Game/RTS_Survival/Maps/UnitTests/UT_Nomadics'; Flags = @('-BarbedWireValidate', '-RTSLogPlayerCommands'); Pattern = 'RTS_BARBED_WIRE_TEST (CHECK|RESULT|SUMMARY|FAIL)|RTS_PLAYER_COMMAND ' },
	@{ Name = 'hedgehog_line'; Map = '/Game/RTS_Survival/Maps/UnitTests/UT_Nomadics'; Flags = @('-HedgehogLineValidate', '-RTSLogPlayerCommands'); Pattern = 'RTS_HEDGEHOG_LINE_TEST (CHECK|RESULT|SUMMARY|FAIL)|RTS_PLAYER_COMMAND ' },
	@{ Name = 'trench_position'; Map = '/Game/RTS_Survival/Maps/UnitTests/UT_Nomadics'; Flags = @('-TrenchPositionPlacementValidate', '-RTSLogPlayerCommands'); Pattern = 'RTS_TRENCH_POSITION_PLACEMENT_TEST (CHECK|RESULT|SUMMARY|FAIL)|RTS_PLAYER_COMMAND ' },
	@{ Name = 'bxp_redeploy'; Alone = $true; Map = $SmallMap; Flags = @('-BxpPackUpRedeployValidate', '-RTSLogPlayerCommands'); Pattern = 'RTS_BXP_REDEPLOY_TEST (CHECK|RESULT|SUMMARY|FAIL)|RTS_PLAYER_COMMAND ' },
	@{ Name = 'ability_area'; Alone = $true; Map = '/Game/RTS_Survival/Maps/UnitTests/UT_Nomadics'; Flags = @('-GlobalAbilityAreaValidate', '-RTSLogPlayerCommands'); Pattern = 'RTS_ABILITY_TEST (CHECK|RESULT|SUMMARY|FAIL)|RTS_PLAYER_COMMAND ' },
	@{ Name = 'sell_mode'; Map = '/Game/RTS_Survival/Maps/UnitTests/UT_Nomadics'; Flags = @('-SellModeValidate', '-RTSLogPlayerCommands'); Pattern = 'RTS_SELL_TEST (CHECK|RESULT|SUMMARY|FAIL)|RTS_PLAYER_COMMAND ' },
	@{ Name = 'host_visibility_reads'; Map = $SmallMap; Flags = @('-HostVisibilityReadsValidate'); Pattern = 'RTS_HOST_VIS_READS_TEST (CHECK|RESULT|SETUP)' },
	@{ Name = 'placement_escape'; Map = $SmallMap; Flags = @('-PlacementEscapeValidate'); Pattern = 'RTS_PLACEMENT_ESCAPE_TEST (CHECK|RESULT|NOTE)' },
	@{ Name = 'player_states'; Map = $SmallMap; Flags = @('-PlayerStatesValidate'); Pattern = 'RTS_PLAYER_STATES_TEST (CHECK|RESULT)' },
	@{ Name = 'tech_research'; Map = '/Game/RTS_Survival/Maps/GerMissions/Ger_MarderStugMission'; Flags = @('-TechResearchTimerValidate'); Pattern = 'RTS_TECH_RESEARCH_TEST (CHECK|RESULT)' },
	@{ Name = 'trains_air'; Map = '/Game/RTS_Survival/Maps/GerMissions/Ger_Trains'; Flags = @('-NomadicAirDeliveryTrainsMission'); Pattern = 'RTS_NOMADIC_AIR_TEST (CHECK|RESULT)' },
	@{ Name = 'forge'; Map = '/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin'; Flags = @('-ForgeStationValidate'); Pattern = 'RTS_FORGE_TEST (PASS|FAIL|SUMMARY)' }
)

function Get-CheckWeight($Check)
{
	if ($Check.Alone) { return [Math]::Max(1, $Parallel) }
	if ($Check.Map -match 'GerMissions') { return [Math]::Min(2, [Math]::Max(1, $Parallel)) }
	return 1
}

function Start-Check($Check)
{
	$Dir = Join-Path $OutRoot $Check.Name
	New-Item -ItemType Directory -Force $Dir | Out-Null
	$Log = Join-Path $Dir 'game.log'
	Remove-Item $Log -ErrorAction SilentlyContinue
	$Arguments = @($Project, $Check.Map, '-game', '-unattended', '-nosound', '-RenderOffscreen', '-windowed',
		'-ResX=1280', '-ResY=720', '-DisablePlugins=Fab,BpGeneratorUltimate', '-NoLiveCoding') + $Check.Flags +
		@("-abslog=$Log")
	$Process = Start-Process -FilePath $Editor -ArgumentList $Arguments -PassThru -WindowStyle Hidden
	# Reading the handle now keeps the exit code readable after the process has ended.
	$null = $Process.Handle
	return @{ Check = $Check; Dir = $Dir; Log = $Log; Process = $Process; Started = Get-Date; Ended = 'exit';
		Weight = (Get-CheckWeight $Check) }
}

function Complete-Check($Run)
{
	$Check = $Run.Check
	$Seconds = [int]((Get-Date) - $Run.Started).TotalSeconds
	$Results = @()
	$Errors = @()
	if (Test-Path $Run.Log)
	{
		# Timestamps and frame numbers are cut so two runs can be compared line by line.
		$Results = Select-String -Path $Run.Log -Pattern $Check.Pattern |
			ForEach-Object { $_.Line -replace '^\[[^\]]*\]\[[^\]]*\]', '' }
		$Errors = Select-String -Path $Run.Log -Pattern 'Message dialog closed.*text: (.*)$', '\]Log\w+: Error: (.*)$' |
			ForEach-Object { $_.Matches[0].Groups[1].Value } | Group-Object | Sort-Object Name |
			ForEach-Object { '{0,6} {1}' -f $_.Count, $_.Name }
	}
	$Results | Set-Content -Encoding utf8 (Join-Path $Run.Dir 'results.txt')
	$Errors | Set-Content -Encoding utf8 (Join-Path $Run.Dir 'errors.txt')
	"=== $($Check.Name) $($Run.Ended) exit=$($Run.Process.ExitCode) seconds=$Seconds result_lines=$($Results.Count) error_kinds=$($Errors.Count)"
	$Results | Select-Object -Last 4 | ForEach-Object { "    $_" }
}

$Capacity = [Math]::Max(1, $Parallel)
$Waiting = New-Object System.Collections.ArrayList
foreach ($Check in $Checks)
{
	if ($Only.Count -gt 0 -and $Only -notcontains $Check.Name) { continue }
	$null = $Waiting.Add($Check)
}
$Running = New-Object System.Collections.ArrayList
while ($Waiting.Count -gt 0 -or $Running.Count -gt 0)
{
	$Used = 0
	foreach ($Run in $Running) { $Used += $Run.Weight }
	# In list order: the next check waits until it fits, so the order of the starts stays the same.
	while ($Waiting.Count -gt 0)
	{
		$NextWeight = Get-CheckWeight $Waiting[0]
		if ($Running.Count -gt 0 -and $Used + $NextWeight -gt $Capacity) { break }
		$Run = Start-Check $Waiting[0]
		$Waiting.RemoveAt(0)
		$null = $Running.Add($Run)
		$Used += $Run.Weight
	}
	Start-Sleep -Seconds 2
	foreach ($Run in @($Running))
	{
		if (-not $Run.Process.HasExited)
		{
			if (((Get-Date) - $Run.Started).TotalMinutes -lt $TimeoutMinutes) { continue }
			# Only the process this script started is stopped.
			Stop-Process -Id $Run.Process.Id -Force
			$Run.Process.WaitForExit(10000) | Out-Null
			$Run.Ended = 'TIMEOUT'
		}
		Complete-Check $Run
		$Running.Remove($Run)
	}
}
'ALL DONE'
