# Runs the vehicle wreck camera shake test headless (UVehicleWreckShakeTestSubsystem, map tests only).
# Needs a DebugGame (or Development) editor build that contains the subsystem.
#   .\run_vehicle_wreck_shake_test.ps1
#   .\run_vehicle_wreck_shake_test.ps1 -Configuration Development
# Kubelwagen / Panzer IV H / Maus of player 1 blow up in front of the RTS camera on RTS_ToCopySmall: each must start
# its own wreck shake with peak camera deviation light < medium < heavy; an off-screen Maus, the shake option off and a
# cinematic take-over must not shake; three wrecks in one frame merge into one capped heavy shake.
# Exit code 0 only when the log has RTS_WRECK_SHAKE_TEST RESULT PASS.
param(
	[string]$Configuration = 'DebugGame',
	[string]$Map = '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall',
	[int]$TimeoutSeconds = 600,
	# Real frame timing, hitches included: checks the shake survives a slow frame at the moment of death.
	[switch]$RealTime
)

$Engine = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64'
$Exe = if ($Configuration -eq 'Development') { "$Engine\UnrealEditor-Cmd.exe" } else { "$Engine\UnrealEditor-Win64-DebugGame-Cmd.exe" }
$Project = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject'
$OutputDirectory = 'D:\UE5Projects\RTS_Survival\Saved\VehicleWreckShakeTest\' + (Get-Date -Format 'yyyyMMdd_HHmmss')
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
$Log = Join-Path $OutputDirectory 'vehicle_wreck_shake.log'

$Arguments = @($Project, $Map, '-game', '-unattended', '-nop4', '-nosound',
	'-RenderOffscreen', '-windowed', '-ResX=640', '-ResY=360',
	'-DisablePlugins=Fab,BpGeneratorUltimate', '-VehicleWreckShakeTest', '-LogCmds="LogRTSWreckShake Verbose"',
	"-abslog=$Log")

# Fixed 60 Hz game time by default: the slow headless frame rate samples the short kick too coarsely to compare peaks.
if (-not $RealTime) { $Arguments += @('-UseFixedTimeStep', '-FPS=60') }

Write-Output "== Vehicle wreck shake -> $Log"
$Process = Start-Process -FilePath $Exe -ArgumentList $Arguments -PassThru -WindowStyle Hidden
# Test runs can hang on exit: never let one hold the editor DLL.
if (-not $Process.WaitForExit($TimeoutSeconds * 1000)) {
	Write-Output "Timed out after $TimeoutSeconds s: stopping the test process."
	Stop-Process -Id $Process.Id -Force
}

$Result = $null
if (Test-Path $Log) {
	Select-String -Path $Log -Pattern 'RTS_WRECK_SHAKE' | ForEach-Object { $_.Line.Substring($_.Line.IndexOf('RTS_WRECK_SHAKE')) }
	$Result = Select-String -Path $Log -Pattern 'RTS_WRECK_SHAKE_TEST RESULT (PASS|FAIL)' | Select-Object -Last 1
}
if ($null -eq $Result) {
	Write-Output "RTS_WRECK_SHAKE_TEST RESULT FAIL reasons=no_result_line log=$Log"
	exit 1
}
if ($Result.Line -match 'RESULT PASS') { exit 0 } else { exit 1 }
