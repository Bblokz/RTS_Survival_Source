# Runs -ShieldRailMedBayValidate on the DebugGame build: med bays heal real squads, and every interruption leaves a normal squad
# (code: Buildings/ShieldRail/MedBay/Tests/ShieldRailMedBayTestSubsystem.cpp; see Source/Docs/Units/ShieldRailMedBay.md).
# -First N starts at a scenario, -One stops after it. -Shots takes pictures too: needs a graphics card, use the gpu lock.
# Exit code 0 only when the test passed.
param([int]$TimeoutMinutes = 40, [int]$First = 0, [switch]$One, [switch]$Shots, [switch]$Close, [string]$Name = 'validate')
$OutDir = 'D:\UE5Projects\RTS_Survival\Saved\ShieldRailKit\hq2\med\game_test'
New-Item -ItemType Directory -Force $OutDir | Out-Null
$Log = "$OutDir\${Name}_$(Get-Date -Format HHmmss).log"
$Exe = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe'
$Arguments = @('D:\UE5Projects\RTS_Survival\RTS_Survival.uproject', '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall',
	'-game', '-unattended', '-nosound', '-nosplash', '-NoLiveCoding', '-DisablePlugins=Fab,BpGeneratorUltimate',
	'-ShieldRailMedBayValidate', "-ShieldRailMedBayFirst=$First", "-abslog=$Log")
if ($One) { $Arguments += '-ShieldRailMedBayOne' }
if ($Close) { $Arguments += '-ShieldRailMedBayClose' }
if ($Shots) {
	New-Item -ItemType Directory -Force "$OutDir\$Name" | Out-Null
	$Arguments += @('-RenderOffscreen', '-ResX=1920', '-ResY=1080', '-ForceRes', "-ShieldRailMedBayShots=$OutDir\$Name")
} else { $Arguments += '-nullrhi' }
$Process = Start-Process -FilePath $Exe -ArgumentList $Arguments -PassThru -WindowStyle Hidden
if (-not $Process.WaitForExit($TimeoutMinutes * 60000)) {
	Write-Output 'RTS_SHIELD_RAIL_MEDBAY runner timeout, killing the game'
	Stop-Process -Id $Process.Id -Force
}
Write-Output "LOG $Log"
Select-String -Path $Log -Pattern 'RTS_SHIELD_RAIL_MEDBAY' | ForEach-Object { $_.Line }
if (Select-String -Path $Log -Pattern 'RTS_SHIELD_RAIL_MEDBAY RESULT PASS' -Quiet) { exit 0 }
exit 1
