# Runs the build radius placement rule unit tests (RTS.BuildRadius.*) headless; see Source/Docs/UI/BuildRadiusZone.md.
# Needs an editor build that contains BuildRadiusPlacementRulesTests.cpp.
#   .\run_build_radius_rules_tests.ps1                         # Development editor
#   .\run_build_radius_rules_tests.ps1 -Configuration DebugGame
# Exit code 0 only when every RTS.BuildRadius test passed.
param(
	[string]$Configuration = 'Development',
	[string]$OutputDirectory = ''
)

$Engine = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64'
$Exe = if ($Configuration -eq 'Development') { "$Engine\UnrealEditor-Cmd.exe" } else { "$Engine\UnrealEditor-Win64-DebugGame-Cmd.exe" }
$Project = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject'
if ($OutputDirectory -eq '') {
	$OutputDirectory = 'D:\UE5Projects\RTS_Survival\Saved\BuildRadiusZone\rules_' + (Get-Date -Format 'yyyyMMdd_HHmmss')
}
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
$Log = Join-Path $OutputDirectory 'rules_tests.log'

$Arguments = @($Project, '-ExecCmds="Automation RunTests RTS.BuildRadius; Quit"', '-unattended', '-nullrhi', '-nosplash',
	'-NoLiveCoding', '-nop4', '-DisablePlugins=Fab,BpGeneratorUltimate', "-abslog=$Log")
Write-Output "== build radius rules tests -> $Log"
$Process = Start-Process -FilePath $Exe -ArgumentList $Arguments -PassThru -WindowStyle Hidden
if (-not $Process.WaitForExit(900000)) {
	Write-Output 'RTS_BUILD_RADIUS_RULES runner timeout, killing the editor'
	Stop-Process -Id $Process.Id -Force
}

$Completed = @()
if (Test-Path $Log) {
	Select-String -Path $Log -Pattern 'Test Completed\. Result=\{(Success|Fail)\}.*RTS\.BuildRadius|Expected .*RTS\.BuildRadius|LogAutomationController: Error' |
		ForEach-Object { $_.Line }
	$Completed = @(Select-String -Path $Log -Pattern 'Test Completed\. Result=\{(Success|Fail)\}.*RTS\.BuildRadius')
}
$Failed = @($Completed | Where-Object { $_.Line -match 'Result=\{Fail\}' })
Write-Output ''
if ($Completed.Count -eq 0) {
	Write-Output "RTS_BUILD_RADIUS_RULES RESULT FAIL reasons=no_tests_ran log=$Log"
	exit 1
}
if ($Failed.Count -gt 0) {
	Write-Output "RTS_BUILD_RADIUS_RULES RESULT FAIL failed=$($Failed.Count) of $($Completed.Count)"
	exit 1
}
Write-Output "RTS_BUILD_RADIUS_RULES RESULT PASS tests=$($Completed.Count)"
exit 0
