# Run skirmish unit tests, a Soviet versus Strike Division duel, and both factions' economy scenarios.
param(
	[string]$Editor = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe',
	[string]$Project = (Resolve-Path "$PSScriptRoot\..\..\..\RTS_Survival.uproject"),
	[ValidateSet('All', 'Units', 'Duel', 'Economy', 'StrikeEconomy', 'Crane', 'StrikeCrane', 'Trench')] [string]$Suite = 'All'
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
