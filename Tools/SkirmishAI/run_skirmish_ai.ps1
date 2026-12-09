# Run skirmish unit tests, a Soviet versus Strike Division duel, and both factions' economy scenarios.
param(
	[string]$Editor = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe',
	[string]$Project = (Resolve-Path "$PSScriptRoot\..\..\..\RTS_Survival.uproject"),
	[ValidateSet('All', 'Units', 'Duel', 'DuelStrikeTrench', 'Economy', 'StrikeEconomy', 'Crane', 'StrikeCrane', 'Trench', 'ColdMortar')] [string]$Suite = 'All'
)
$ErrorActionPreference = 'Stop'
$Root = Join-Path (Split-Path $Project) ('Saved\SkirmishAI\' + (Get-Date -Format 'yyyyMMdd_HHmmss'))
New-Item -ItemType Directory -Force $Root | Out-Null
Write-Output "Results directory $Root"

function Invoke-SkirmishTest($Name, $LaunchArgs) {
	$Log = Join-Path $Root "$Name.log"
	$Arguments = @("`"$Project`"", '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall', '-unattended',
		'-nosound', '-nop4', '-DisablePlugins=Fab,BpGeneratorUltimate', "`"-abslog=$Log`"") + $LaunchArgs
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
