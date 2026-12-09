# Runs the headless map tests of the trench positions (MG 42, Panzerschreck, mortar, observation post, DShK):
#   Placement  -TrenchPositionPlacementValidate on UT_Nomadics        menu, ghost snap, refusals, prices, sale refund
#   Crew       -TrenchPositionCrewValidate on TestCover/TestFieldTrench  move preview, manning, 360 degrees, silence
#   AI         -TrenchPositionAIValidate on RTS_ToCopySmall           campaign Soviets, Soviet skirmish, Strike Division
# A run that ends without a RESULT line (the editor's startup crash) is tried again.
# -CaptureDirectory <folder> renders offscreen instead of -nullrhi and has the Placement and Crew suites write
# screenshots there: the Barriers tab with the ghost on the trench, every position from both sides, the manned gun.
param(
	[string]$Editor = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe',
	[string]$Project = (Resolve-Path "$PSScriptRoot\..\..\..\RTS_Survival.uproject"),
	[ValidateSet('All', 'Placement', 'Crew', 'AI')] [string]$Suite = 'All',
	[int]$Attempts = 3,
	[string]$CaptureDirectory = ''
)
$ErrorActionPreference = 'Stop'
$Root = Join-Path (Split-Path $Project) ('Saved\TrenchPositionTests\' + (Get-Date -Format 'yyyyMMdd_HHmmss'))
New-Item -ItemType Directory -Force $Root | Out-Null
Write-Output "Results directory $Root"

$Tests = @(
	@{ Name = 'Placement'; Map = '/Game/RTS_Survival/Maps/UnitTests/UT_Nomadics'; Switch = '-TrenchPositionPlacementValidate'; Tag = 'RTS_TRENCH_POSITION_PLACEMENT_TEST' },
	@{ Name = 'Crew'; Map = '/Game/RTS_Survival/Maps/TestCover/TestFieldTrench'; Switch = '-TrenchPositionCrewValidate'; Tag = 'RTS_TRENCH_POSITION_CREW_TEST' },
	@{ Name = 'AI'; Map = '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall'; Switch = '-TrenchPositionAIValidate'; Tag = 'RTS_TRENCH_POSITION_AI_TEST' }
)

$RenderArguments = @('-nullrhi')
if ($CaptureDirectory) {
	New-Item -ItemType Directory -Force $CaptureDirectory | Out-Null
	$RenderArguments = @('-RenderOffscreen', '-windowed', '-ResX=1600', '-ResY=900', "`"-TrenchPositionCapture=$CaptureDirectory`"")
}

$Failed = @()
foreach ($Test in $Tests) {
	if ($Suite -ne 'All' -and $Suite -ne $Test.Name) { continue }
	$Result = $null
	for ($Attempt = 1; $Attempt -le $Attempts -and -not $Result; $Attempt++) {
		$Log = Join-Path $Root ("{0}_{1}.log" -f $Test.Name, $Attempt)
		$Arguments = @("`"$Project`"", $Test.Map, '-game', $Test.Switch, '-unattended', '-nosound', '-nop4',
			'-nosplash', '-DisablePlugins=Fab,BpGeneratorUltimate', "`"-abslog=$Log`"") + $RenderArguments
		$Process = Start-Process $Editor -ArgumentList $Arguments -PassThru -WindowStyle Hidden
		if (-not $Process.WaitForExit(900000)) { $Process.Kill() }
		$Result = Select-String -Path $Log -Pattern ($Test.Tag + ' RESULT') | Select-Object -Last 1
		if (-not $Result) { Write-Output "$($Test.Name): attempt $Attempt ended without a result, see $Log" }
	}
	Select-String -Path $Log -Pattern ($Test.Tag + ' check=') | ForEach-Object { $_.Line -replace '^.*?' + $Test.Tag, $Test.Name }
	if ($Result -and $Result.Line -match 'RESULT PASS') {
		Write-Output "$($Test.Name): PASS"
	} else {
		Write-Output "$($Test.Name): FAIL"
		$Failed += $Test.Name
	}
}
if ($Failed.Count -gt 0) { throw "Failed: $($Failed -join ', '). Logs in $Root" }
Write-Output 'All trench position tests passed.'
