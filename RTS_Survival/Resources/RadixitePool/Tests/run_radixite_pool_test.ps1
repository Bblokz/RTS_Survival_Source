# Runs the radixite crater pool map test headless (URadixitePoolTestSubsystem, -RadixitePoolValidate).
# Needs a DebugGame (or Development) editor build that contains the subsystem.
#   .\run_radixite_pool_test.ps1
# Exit code 0 only when the log ends with RTS_RADIXITE_POOL_TEST RESULT PASS.
param(
	[string]$Map = '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall',
	[string]$Configuration = 'DebugGame',
	[string]$OutputDirectory = ''
)

$Engine = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64'
$Exe = if ($Configuration -eq 'Development') { "$Engine\UnrealEditor-Cmd.exe" } else { "$Engine\UnrealEditor-Win64-DebugGame-Cmd.exe" }
$Project = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject'
if ($OutputDirectory -eq '') {
	$OutputDirectory = 'D:\UE5Projects\RTS_Survival\Saved\RadixitePoolTest\' + (Get-Date -Format 'yyyyMMdd_HHmmss')
}
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
$Log = Join-Path $OutputDirectory 'radixite_pool.log'

$Arguments = @($Project, $Map, '-game', '-unattended', '-nop4', '-nosound', '-nullrhi',
	'-DisablePlugins=Fab,BpGeneratorUltimate', '-RadixitePoolValidate', "-abslog=$Log")

Write-Output "== radixite pool test -> $Log"
$Process = Start-Process -FilePath $Exe -ArgumentList $Arguments -PassThru -WindowStyle Hidden
$Process.WaitForExit()

$Result = $null
if (Test-Path $Log) {
	Select-String -Path $Log -Pattern 'RTS_RADIXITE_POOL_TEST (check|pool)|RTS_RADIXITE_POOL_TEST .* path=NONE' |
		ForEach-Object { $_.Line.Substring([Math]::Max(0, $_.Line.IndexOf('RTS_'))) }
	$Result = Select-String -Path $Log -Pattern 'RTS_RADIXITE_POOL_TEST RESULT (PASS|FAIL)' | Select-Object -Last 1
}
if ($null -eq $Result) {
	$Line = "RTS_RADIXITE_POOL_TEST RESULT FAIL reasons=no_result_line exit_code=$($Process.ExitCode) log=$Log"
} else {
	$Line = $Result.Line.Substring($Result.Line.IndexOf('RTS_RADIXITE_POOL_TEST'))
}
Write-Output ''
Write-Output $Line
if ($Line -match '^RTS_RADIXITE_POOL_TEST RESULT PASS') { exit 0 } else { exit 1 }
