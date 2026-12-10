# Runs the HE shell knockdown test headless (UHEShellKnockdownTestSubsystem, map tests only).
# Needs a DebugGame (or Development) editor build that contains the subsystem.
#   .\run_he_shell_knockdown_test.ps1
#   .\run_he_shell_knockdown_test.ps1 -At "16796,-15808" -Configuration Development
# Shells of 75, 150 and 380 mm HE land beside Mosin squads on RTS_ToCopySmall: the radius grows with the calibre,
# 50 mm HE, 150 mm AP and the shooter's own or allied soldiers are left standing, and everyone stands up again.
# Exit code 0 only when the log has RTS_HE_KNOCKDOWN_TEST RESULT PASS.
param(
	[string]$Configuration = 'DebugGame',
	[string]$At = '',
	[string]$Map = '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall'
)

$Engine = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64'
$Exe = if ($Configuration -eq 'Development') { "$Engine\UnrealEditor-Cmd.exe" } else { "$Engine\UnrealEditor-Win64-DebugGame-Cmd.exe" }
$Project = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject'
$OutputDirectory = 'D:\UE5Projects\RTS_Survival\Saved\HEShellKnockdownTest\' + (Get-Date -Format 'yyyyMMdd_HHmmss')
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
$Log = Join-Path $OutputDirectory 'he_shell_knockdown.log'

$Arguments = @($Project, $Map, '-game', '-unattended', '-nop4', '-nosound',
	'-RenderOffscreen', '-windowed', '-ResX=640', '-ResY=360',
	'-DisablePlugins=Fab,BpGeneratorUltimate', '-HEShellKnockdownTest', "-abslog=$Log")
if ($At -ne '') { $Arguments += "-HEShellKnockdownTestAt=$At" }

Write-Output "== HE shell knockdown -> $Log"
$Process = Start-Process -FilePath $Exe -ArgumentList $Arguments -PassThru -WindowStyle Hidden
$Process.WaitForExit()

$Result = $null
if (Test-Path $Log) {
	Select-String -Path $Log -Pattern 'RTS_HE_KNOCKDOWN' | ForEach-Object { $_.Line.Substring($_.Line.IndexOf('RTS_HE_KNOCKDOWN')) }
	$Result = Select-String -Path $Log -Pattern 'RTS_HE_KNOCKDOWN_TEST RESULT (PASS|FAIL)' | Select-Object -Last 1
}
if ($null -eq $Result) {
	Write-Output "RTS_HE_KNOCKDOWN_TEST RESULT FAIL reasons=no_result_line exit_code=$($Process.ExitCode) log=$Log"
	exit 1
}
if ($Result.Line -match 'RESULT PASS') { exit 0 } else { exit 1 }
