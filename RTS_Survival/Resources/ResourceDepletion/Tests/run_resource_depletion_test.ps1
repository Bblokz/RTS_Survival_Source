# Runs the resource depletion map test headless (UResourceDepletionTestSubsystem, -ResourceDepletionValidate).
# Needs a DebugGame (or Development) editor build that contains the subsystem.
#   .\run_resource_depletion_test.ps1
#   .\run_resource_depletion_test.ps1 -Shots   (rendered window; pictures at 0/50/90% in <output>\shots)
# Exit code 0 only when the log ends with RTS_DEPLETION_TEST RESULT PASS.
param(
	[string]$Map = '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall',
	[string]$Configuration = 'DebugGame',
	[string]$OutputDirectory = '',
	[switch]$Shots
)

$Engine = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64'
$Exe = if ($Configuration -eq 'Development') { "$Engine\UnrealEditor-Cmd.exe" } else { "$Engine\UnrealEditor-Win64-DebugGame-Cmd.exe" }
$Project = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject'
if ($OutputDirectory -eq '') {
	$OutputDirectory = 'D:\UE5Projects\RTS_Survival\Saved\ResourceDepletionTest\' + (Get-Date -Format 'yyyyMMdd_HHmmss')
}
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
$Log = Join-Path $OutputDirectory 'resource_depletion.log'

$Arguments = @($Project, $Map, '-game', '-unattended', '-nop4', '-nosound', '-nullrhi',
	'-DisablePlugins=Fab,BpGeneratorUltimate', '-ResourceDepletionValidate', "-abslog=$Log")
if ($Shots) {
	# A small rendered window instead of -nullrhi (spares GPU memory), with the GUI executable.
	$Exe = $Exe -replace '-Cmd\.exe$', '.exe'
	$ShotFolder = Join-Path $OutputDirectory 'shots'
	New-Item -ItemType Directory -Force $ShotFolder | Out-Null
	$Arguments = @($Arguments | Where-Object { $_ -ne '-nullrhi' }) + @('-windowed', '-ResX=1280', '-ResY=720',
		"-ResourceDepletionShots=$ShotFolder")
}

Write-Output "== resource depletion test -> $Log"
$Process = Start-Process -FilePath $Exe -ArgumentList $Arguments -PassThru -WindowStyle Hidden
$Process.WaitForExit()

$Result = $null
if (Test-Path $Log) {
	Select-String -Path $Log -Pattern 'RTS_DEPLETION_TEST check=FAIL|RTS_DEPLETION_TEST step' |
		ForEach-Object { $_.Line.Substring([Math]::Max(0, $_.Line.IndexOf('RTS_'))) }
	$Result = Select-String -Path $Log -Pattern 'RTS_DEPLETION_TEST RESULT (PASS|FAIL)' | Select-Object -Last 1
}
if ($null -eq $Result) {
	$Line = "RTS_DEPLETION_TEST RESULT FAIL reasons=no_result_line exit_code=$($Process.ExitCode) log=$Log"
} else {
	$Line = $Result.Line.Substring($Result.Line.IndexOf('RTS_DEPLETION_TEST'))
}
Write-Output ''
Write-Output $Line
if ($Line -match '^RTS_DEPLETION_TEST RESULT PASS') { exit 0 } else { exit 1 }
