# Runs -ShieldRailRepairValidate on the DebugGame build: sends damaged vehicles through the repair bay of a rail HQ and breaks the
# repair off in every phase (code: Buildings/ShieldRail/RepairBay/Tests/ShieldRailRepairTestSubsystem.cpp).
# -Fleet sends every Soviet vehicle through once instead; -Only T-28+KV-5 takes those with one of these in the name. -Shots takes pictures: needs a graphics card, use the gpu lock.
# Exit code 0 only when the test passed.
param([int]$TimeoutMinutes = 40, [switch]$Fleet, [switch]$Shots, [string]$Map = 'SK_Greenhouse', [string]$Only = '')
$OutDir = 'D:\UE5Projects\RTS_Survival\Saved\ShieldRailKit\hq2\repair\game_test'
New-Item -ItemType Directory -Force $OutDir | Out-Null
$Log = "$OutDir\validate_$(Get-Date -Format HHmmss).log"
$Exe = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe'
$Arguments = @('D:\UE5Projects\RTS_Survival\RTS_Survival.uproject', "/Game/RTS_Survival/Maps/Skirmish/$Map",
	"-SkirmishRailMap=$Map",
	'-game', '-nullrhi', '-unattended', '-nosound', '-nosplash', '-NoLiveCoding', '-DisablePlugins=Fab,BpGeneratorUltimate',
	'-ShieldRailRepairValidate', "-abslog=$Log")
if ($Fleet) { $Arguments += '-ShieldRailRepairFleet' }
if ($Only) { $Arguments += "-ShieldRailRepairOnly=$Only" }
if ($Shots) {
	$Arguments = @($Arguments | Where-Object { $_ -ne '-nullrhi' }) + @('-RenderOffscreen', '-ResX=1920', '-ResY=1080', '-ForceRes',
		"-ShieldRailRepairShots=$OutDir\shots")
}
$Process = Start-Process -FilePath $Exe -ArgumentList $Arguments -PassThru -WindowStyle Hidden
if (-not $Process.WaitForExit($TimeoutMinutes * 60000)) {
	Write-Output 'RTS_SHIELD_RAIL_REPAIR runner timeout, killing the game'
	Stop-Process -Id $Process.Id -Force
}
Write-Output "LOG $Log"
Select-String -Path $Log -Pattern 'RTS_SHIELD_RAIL_REPAIR' | ForEach-Object { $_.Line }
if (Select-String -Path $Log -Pattern 'RTS_SHIELD_RAIL_REPAIR RESULT PASS' -Quiet) { exit 0 }
exit 1
