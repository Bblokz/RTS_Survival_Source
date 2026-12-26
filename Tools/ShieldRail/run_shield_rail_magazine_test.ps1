# Runs -ShieldRailMagazineValidate on the DebugGame build: buys a sunken magazine and its cart through the menu and watches whole
# rounds, a broken-off load and the explosion (code: Buildings/ShieldRail/Magazine/Tests/ShieldRailMagazineTestSubsystem.cpp).
# -Shots takes pictures too: needs a graphics card, use the gpu lock. Exit code 0 only when the test passed.
param([int]$TimeoutMinutes = 25, [switch]$Shots, [string]$Map = 'SK_Greenhouse')
$OutDir = 'D:\UE5Projects\RTS_Survival\Saved\ShieldRailKit\mag\game_test'
New-Item -ItemType Directory -Force $OutDir | Out-Null
$Log = "$OutDir\validate_$(Get-Date -Format HHmmss).log"
$Exe = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe'
$Arguments = @('D:\UE5Projects\RTS_Survival\RTS_Survival.uproject', "/Game/RTS_Survival/Maps/Skirmish/$Map",
	"-SkirmishRailMap=$Map",
	'-game', '-nullrhi', '-unattended', '-nosound', '-nosplash', '-NoLiveCoding', '-DisablePlugins=Fab,BpGeneratorUltimate',
	'-ShieldRailMagazineValidate', "-abslog=$Log")
if ($Shots) {
	$Arguments = @($Arguments | Where-Object { $_ -ne '-nullrhi' }) + @('-RenderOffscreen', '-ResX=1920', '-ResY=1080', '-ForceRes',
		"-ShieldRailMagazineShots=$OutDir\shots")
}
$Process = Start-Process -FilePath $Exe -ArgumentList $Arguments -PassThru -WindowStyle Hidden
if (-not $Process.WaitForExit($TimeoutMinutes * 60000)) {
	Write-Output 'RTS_SHIELD_RAIL_MAGAZINE runner timeout, killing the game'
	Stop-Process -Id $Process.Id -Force
}
Write-Output "LOG $Log"
Select-String -Path $Log -Pattern 'RTS_SHIELD_RAIL_MAGAZINE' | ForEach-Object { $_.Line }
if (Select-String -Path $Log -Pattern 'RTS_SHIELD_RAIL_MAGAZINE RESULT PASS' -Quiet) { exit 0 }
exit 1
