# Runs the squad move preview map test on a real field trench: -SquadMovePreviewValidate -SquadMovePreviewTrenchSpread
# on TestCover/TestFieldTrench (DebugGame, -nullrhi). Drags the rotation arrow from the trench step nearest the
# player squads, checks the spread, issues the order and expects every soldier on his previewed step.
# See Source/Docs/UI/TrenchSpreadDrag.md. A run that ends without a RESULT line is tried again.
param(
	[string]$Editor = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe',
	[string]$Project = (Resolve-Path "$PSScriptRoot\..\..\..\RTS_Survival.uproject"),
	[int]$Attempts = 2
)
$ErrorActionPreference = 'Stop'
$Root = Join-Path (Split-Path $Project) ('Saved\SquadMovePlanner\trench_spread_' + (Get-Date -Format 'yyyyMMdd_HHmmss'))
New-Item -ItemType Directory -Force $Root | Out-Null
$Tag = 'RTS_SQUAD_PREVIEW_TEST'
$Result = $null
for ($Attempt = 1; $Attempt -le $Attempts -and -not $Result; $Attempt++) {
	$Log = Join-Path $Root ("TrenchSpread_{0}.log" -f $Attempt)
	$Arguments = @("`"$Project`"", '/Game/RTS_Survival/Maps/TestCover/TestFieldTrench', '-game', '-SquadMovePreviewValidate',
		'-SquadMovePreviewTrenchSpread', '-unattended', '-nosound', '-nop4', '-nosplash', '-nullrhi',
		'-DisablePlugins=Fab,BpGeneratorUltimate', "`"-abslog=$Log`"")
	$Process = Start-Process $Editor -ArgumentList $Arguments -PassThru -WindowStyle Hidden
	# The scenario does not quit the game once it logged its result; stop it then.
	$Deadline = (Get-Date).AddMinutes(15)
	while (-not $Process.HasExited -and (Get-Date) -lt $Deadline) {
		Start-Sleep -Seconds 5
		if ((Test-Path $Log) -and (Select-String -Path $Log -Pattern ($Tag + ' RESULT') -Quiet)) { break }
	}
	if (-not $Process.HasExited) { Stop-Process -Id $Process.Id -Force }
	$Result = Select-String -Path $Log -Pattern ($Tag + ' RESULT') | Select-Object -Last 1
	if (-not $Result) { Write-Output "attempt $Attempt ended without a result, see $Log" }
}
Select-String -Path $Log -Pattern ($Tag + ' (check=|trench|issued)') | ForEach-Object { $_.Line -replace ('^.*?' + $Tag), $Tag }
if ($Result -and $Result.Line -match 'RESULT PASS') {
	Write-Output "TRENCH SPREAD MAP TEST: PASS ($Log)"
	exit 0
}
Write-Output "TRENCH SPREAD MAP TEST: FAIL ($Log)"
exit 1
