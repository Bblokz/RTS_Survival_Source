# Runs -ShieldRailStorageValidate headless on the DebugGame build: harvesters deliver to the stores of a rail HQ
# (code: Buildings/ShieldRail/Storage/Tests/ShieldRailStorageTestSubsystem.cpp; see Source/Docs/Units/ShieldRailStorage.md).
# Exit code 0 only when the test passed.
param([int]$TimeoutMinutes = 12)
$OutDir = 'D:\UE5Projects\RTS_Survival\Saved\ShieldRailKit\storage_test'
New-Item -ItemType Directory -Force $OutDir | Out-Null
$Log = "$OutDir\validate_$(Get-Date -Format HHmmss).log"
$Exe = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe'
$Arguments = @('D:\UE5Projects\RTS_Survival\RTS_Survival.uproject', '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall',
	'-game', '-nullrhi', '-unattended', '-nosound', '-nosplash', '-NoLiveCoding', '-DisablePlugins=Fab,BpGeneratorUltimate',
	'-ShieldRailStorageValidate', "-abslog=$Log")
$Process = Start-Process -FilePath $Exe -ArgumentList $Arguments -PassThru -WindowStyle Hidden
if (-not $Process.WaitForExit($TimeoutMinutes * 60000)) {
	Write-Output 'RTS_SHIELD_RAIL_STORAGE runner timeout, killing the game'
	Stop-Process -Id $Process.Id -Force
}
Write-Output "LOG $Log"
Select-String -Path $Log -Pattern 'RTS_SHIELD_RAIL_STORAGE' | ForEach-Object { $_.Line }
if (Select-String -Path $Log -Pattern 'RTS_SHIELD_RAIL_STORAGE RESULT PASS' -Quiet) { exit 0 }
exit 1
