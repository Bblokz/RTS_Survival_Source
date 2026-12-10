# Runs the squad move planner unit tests (RTS.SquadMovePlanner.*) headless, the trench spread drag included;
# see Source/Docs/UI/TrenchSpreadDrag.md. Needs an editor build that contains SquadMovePlannerTests.cpp.
#   .\run_squad_move_planner_tests.ps1 -Configuration DebugGame
# Exit code 0 only when every RTS.SquadMovePlanner test passed.
param(
	[string]$Configuration = 'Development',
	[string]$OutputDirectory = ''
)

$Engine = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64'
$Exe = if ($Configuration -eq 'Development') { "$Engine\UnrealEditor-Cmd.exe" } else { "$Engine\UnrealEditor-Win64-DebugGame-Cmd.exe" }
$Project = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject'
if ($OutputDirectory -eq '') {
	$OutputDirectory = 'D:\UE5Projects\RTS_Survival\Saved\SquadMovePlanner\tests_' + (Get-Date -Format 'yyyyMMdd_HHmmss')
}
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
$Log = Join-Path $OutputDirectory 'planner_tests.log'

$Arguments = @($Project, '-ExecCmds="Automation RunTests RTS.SquadMovePlanner; Quit"', '-unattended', '-nullrhi', '-nosplash',
	'-NoLiveCoding', '-nop4', '-DisablePlugins=Fab,BpGeneratorUltimate', "-abslog=$Log")
Write-Output "== squad move planner tests -> $Log"
$Process = Start-Process -FilePath $Exe -ArgumentList $Arguments -PassThru -WindowStyle Hidden
if (-not $Process.WaitForExit(900000)) {
	Write-Output 'RTS_SQUAD_MOVE_PLANNER runner timeout, killing the editor'
	Stop-Process -Id $Process.Id -Force
}

$Completed = @()
if (Test-Path $Log) {
	Select-String -Path $Log -Pattern 'Test Completed\. Result=\{(Success|Fail)\}.*RTS\.SquadMovePlanner|Expected .*RTS\.SquadMovePlanner|LogAutomationController: Error' |
		ForEach-Object { $_.Line }
	$Completed = @(Select-String -Path $Log -Pattern 'Test Completed\. Result=\{(Success|Fail)\}.*RTS\.SquadMovePlanner')
}
$Failed = @($Completed | Where-Object { $_.Line -match 'Result=\{Fail\}' })
Write-Output ''
if ($Completed.Count -eq 0) {
	Write-Output "RTS_SQUAD_MOVE_PLANNER RESULT FAIL reasons=no_tests_ran log=$Log"
	exit 1
}
if ($Failed.Count -gt 0) {
	Write-Output "RTS_SQUAD_MOVE_PLANNER RESULT FAIL failed=$($Failed.Count) of $($Completed.Count)"
	exit 1
}
Write-Output "RTS_SQUAD_MOVE_PLANNER RESULT PASS tests=$($Completed.Count)"
exit 0
