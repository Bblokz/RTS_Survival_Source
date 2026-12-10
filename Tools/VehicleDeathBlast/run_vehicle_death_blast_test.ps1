# Runs the vehicle death blast test headless (UVehicleDeathBlastTestSubsystem, map tests only).
# Needs a DebugGame (or Development) editor build that contains the subsystem.
#   .\run_vehicle_death_blast_test.ps1
#   .\run_vehicle_death_blast_test.ps1 -At "16796,-15808" -Configuration Development
# A Kubelwagen and a Maus of player 1 are destroyed next to allied Mosin squads at three distances from each hull on
# RTS_ToCopySmall: the Maus must reach further and hit harder, exactly the squads in reach are damaged and knocked
# down, everyone stands up again, and a squad knocked down mid-move finishes its move.
# Exit code 0 only when the log has RTS_DEATH_BLAST_TEST RESULT PASS.
param(
	[string]$Configuration = 'DebugGame',
	[string]$At = '',
	[string]$Map = '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall'
)

$Engine = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64'
$Exe = if ($Configuration -eq 'Development') { "$Engine\UnrealEditor-Cmd.exe" } else { "$Engine\UnrealEditor-Win64-DebugGame-Cmd.exe" }
$Project = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject'
$OutputDirectory = 'D:\UE5Projects\RTS_Survival\Saved\VehicleDeathBlastTest\' + (Get-Date -Format 'yyyyMMdd_HHmmss')
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
$Log = Join-Path $OutputDirectory 'vehicle_death_blast.log'

$Arguments = @($Project, $Map, '-game', '-unattended', '-nop4', '-nosound',
	'-RenderOffscreen', '-windowed', '-ResX=640', '-ResY=360',
	'-DisablePlugins=Fab,BpGeneratorUltimate', '-VehicleDeathBlastTest', "-abslog=$Log")
if ($At -ne '') { $Arguments += "-VehicleDeathBlastTestAt=$At" }

Write-Output "== Vehicle death blast -> $Log"
$Process = Start-Process -FilePath $Exe -ArgumentList $Arguments -PassThru -WindowStyle Hidden
$Process.WaitForExit()

$Result = $null
if (Test-Path $Log) {
	Select-String -Path $Log -Pattern 'RTS_DEATH_BLAST' | ForEach-Object { $_.Line.Substring($_.Line.IndexOf('RTS_DEATH_BLAST')) }
	$Result = Select-String -Path $Log -Pattern 'RTS_DEATH_BLAST_TEST RESULT (PASS|FAIL)' | Select-Object -Last 1
}
if ($null -eq $Result) {
	Write-Output "RTS_DEATH_BLAST_TEST RESULT FAIL reasons=no_result_line exit_code=$($Process.ExitCode) log=$Log"
	exit 1
}
if ($Result.Line -match 'RESULT PASS') { exit 0 } else { exit 1 }
