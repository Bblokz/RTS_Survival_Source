# Runs the harvester cargo dump map test headless (UHarvesterCargoDumpTestSubsystem, -HarvesterCargoDumpValidate).
# Needs a DebugGame (or Development) editor build that contains the subsystem.
#   .\run_cargo_dump_test.ps1
# Exit code 0 only when the log ends with RTS_CARGO_DUMP_TEST RESULT PASS.
param(
	[string]$Map = '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall',
	[string]$Configuration = 'DebugGame',
	[string]$OutputDirectory = ''
)

$Engine = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64'
$Exe = if ($Configuration -eq 'Development') { "$Engine\UnrealEditor-Cmd.exe" } else { "$Engine\UnrealEditor-Win64-DebugGame-Cmd.exe" }
$Project = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject'
if ($OutputDirectory -eq '') {
	$OutputDirectory = 'D:\UE5Projects\RTS_Survival\Saved\CargoDumpTest\' + (Get-Date -Format 'yyyyMMdd_HHmmss')
}
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
$Log = Join-Path $OutputDirectory 'cargo_dump.log'

$Arguments = @($Project, $Map, '-game', '-unattended', '-nop4', '-nosound', '-nullrhi',
	'-DisablePlugins=Fab,BpGeneratorUltimate', '-HarvesterCargoDumpValidate', "-abslog=$Log")

Write-Output "== harvester cargo dump test -> $Log"
$Process = Start-Process -FilePath $Exe -ArgumentList $Arguments -PassThru -WindowStyle Hidden
$Process.WaitForExit()

$Result = $null
if (Test-Path $Log) {
	Select-String -Path $Log -Pattern 'RTS_CARGO_DUMP_TEST (check|harvester)|RTS_HARVESTER .* dumped' |
		ForEach-Object { $_.Line.Substring([Math]::Max(0, $_.Line.IndexOf('RTS_'))) }
	$Result = Select-String -Path $Log -Pattern 'RTS_CARGO_DUMP_TEST RESULT (PASS|FAIL)' | Select-Object -Last 1
}
if ($null -eq $Result) {
	$Line = "RTS_CARGO_DUMP_TEST RESULT FAIL reasons=no_result_line exit_code=$($Process.ExitCode) log=$Log"
} else {
	$Line = $Result.Line.Substring($Result.Line.IndexOf('RTS_CARGO_DUMP_TEST'))
}
Write-Output ''
Write-Output $Line
if ($Line -match '^RTS_CARGO_DUMP_TEST RESULT PASS') { exit 0 } else { exit 1 }
