# Runs the sniper rifle test headless (USniperWeaponTestSubsystem, map tests only).
# Needs a DebugGame (or Development) editor build that contains the subsystem.
#   .\run_sniper_weapon_test.ps1
#   .\run_sniper_weapon_test.ps1 -At "16796,-15808" -Configuration Development
# A Gebirgsjaegerin sniper squad of player 1 shoots a held-fire Mosin squad, then a held-fire Pz IV H, on
# RTS_ToCopySmall: every soldier hit must die, the aim laser must show, the tank must survive.
# Exit code 0 only when the log has RTS_SNIPER RESULT PASS.
param(
	[string]$Configuration = 'DebugGame',
	[string]$At = '',
	[string]$Map = '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall'
)

$Engine = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64'
$Exe = if ($Configuration -eq 'Development') { "$Engine\UnrealEditor-Cmd.exe" } else { "$Engine\UnrealEditor-Win64-DebugGame-Cmd.exe" }
$Project = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject'
$OutputDirectory = 'D:\UE5Projects\RTS_Survival\Saved\SniperWeaponTest\' + (Get-Date -Format 'yyyyMMdd_HHmmss')
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
$Log = Join-Path $OutputDirectory 'sniper_weapon.log'

$Arguments = @($Project, $Map, '-game', '-unattended', '-nop4', '-nosound',
	'-RenderOffscreen', '-windowed', '-ResX=640', '-ResY=360',
	'-DisablePlugins=Fab,BpGeneratorUltimate', '-SniperWeaponTest', "-abslog=$Log")
if ($At -ne '') { $Arguments += "-SniperWeaponTestAt=$At" }

Write-Output "== Sniper weapon -> $Log"
$Process = Start-Process -FilePath $Exe -ArgumentList $Arguments -PassThru -WindowStyle Hidden
$Process.WaitForExit()

$Result = $null
if (Test-Path $Log) {
	Select-String -Path $Log -Pattern 'RTS_SNIPER' | ForEach-Object { $_.Line.Substring($_.Line.IndexOf('RTS_SNIPER')) }
	$Result = Select-String -Path $Log -Pattern 'RTS_SNIPER RESULT (PASS|FAIL)' | Select-Object -Last 1
}
if ($null -eq $Result) {
	Write-Output "RTS_SNIPER RESULT FAIL reasons=no_result_line exit_code=$($Process.ExitCode) log=$Log"
	exit 1
}
if ($Result.Line -match 'RESULT PASS') { exit 0 } else { exit 1 }
