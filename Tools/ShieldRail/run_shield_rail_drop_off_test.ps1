# Runs -ShieldRailDropOffValidate headless on the DebugGame build: a cart brings harvester loads to a crane yard and the HQ
# (code: Buildings/ShieldRail/DropOff/Tests/ShieldRailDropOffTestSubsystem.cpp; see Source/Docs/Units/ShieldRailDropOff.md).
# Exit code 0 only when the test passed.
param([int]$TimeoutMinutes = 12)
$OutDir = 'D:\UE5Projects\RTS_Survival\Saved\ShieldRailDropOff\game_test'
New-Item -ItemType Directory -Force $OutDir | Out-Null
$Log = "$OutDir\validate_$(Get-Date -Format HHmmss).log"
$Exe = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe'
$Arguments = @('D:\UE5Projects\RTS_Survival\RTS_Survival.uproject', '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall',
	'-game', '-nullrhi', '-unattended', '-nosound', '-nosplash', '-NoLiveCoding', '-DisablePlugins=Fab,BpGeneratorUltimate',
	'-ShieldRailDropOffValidate', "-abslog=$Log")
$Process = Start-Process -FilePath $Exe -ArgumentList $Arguments -PassThru -WindowStyle Hidden
if (-not $Process.WaitForExit($TimeoutMinutes * 60000)) {
	Write-Output 'RTS_SHIELD_RAIL_DROP_OFF runner timeout, killing the game'
	Stop-Process -Id $Process.Id -Force
}
Write-Output "LOG $Log"
Select-String -Path $Log -Pattern 'RTS_SHIELD_RAIL_DROP_OFF' | ForEach-Object { $_.Line }
if (Select-String -Path $Log -Pattern 'RTS_SHIELD_RAIL_DROP_OFF RESULT PASS' -Quiet) { exit 0 }
exit 1
