# Runs -ShieldRailHarvestCartValidate headless on the DebugGame build, as two games at the same time: a bucket wheel cart digs
# radixite and brings it home; and it makes way, follows orders and drops its load when it is shot
# (code: Buildings/ShieldRail/HarvestCart/Tests/ShieldRailHarvestCartTestSubsystem.cpp; see Source/Docs/Units/ShieldRailHarvestCart.md).
# Exit code 0 only when both passed.
# Part 'reach': track laid by hand marks where the cart can dig; with -Shot <file.png> it takes a picture (graphics card).
param([int]$TimeoutMinutes = 12, [string[]]$Parts = @('digging', 'traffic'), [string]$Shot = '')
$OutDir = 'D:\UE5Projects\RTS_Survival\Saved\ShieldRailHarvestCart\game_test'
New-Item -ItemType Directory -Force $OutDir | Out-Null
$Exe = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe'
$Until = (Get-Date).AddMinutes($TimeoutMinutes)
$Games = foreach ($Part in $Parts) {
	$Log = "$OutDir\$($Part)_$(Get-Date -Format HHmmss).log"
	$Arguments = @('D:\UE5Projects\RTS_Survival\RTS_Survival.uproject', '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall',
		'-game', '-nullrhi', '-unattended', '-nosound', '-nosplash', '-NoLiveCoding', '-DisablePlugins=Fab,BpGeneratorUltimate',
		'-ShieldRailHarvestCartValidate', "-abslog=$Log")
	if ($Part -eq 'traffic') { $Arguments += '-WheelTrafficPart' }
	if ($Part -eq 'reach') { $Arguments += '-WheelReachPart' }
	# What a cart and a T-34 harvester earn at the same ore; faster than real time.
	if ($Part -like 'income-*') { $Arguments += @("-WheelIncomePart=$($Part.Substring(7))", '-benchmark', '-fps=30') }
	if ($Shot -ne '') { $Arguments = @($Arguments | Where-Object { $_ -ne '-nullrhi' }) + @("-WheelReachShot=$Shot", '-RenderOffscreen', '-windowed', '-ForceRes', '-ResX=1920', '-ResY=1080') }
	@{ Part = $Part; Log = $Log; Process = Start-Process -FilePath $Exe -ArgumentList $Arguments -PassThru -WindowStyle Hidden }
}
$Failed = 0
foreach ($Game in $Games) {
	$Left = [Math]::Max(1000, ($Until - (Get-Date)).TotalMilliseconds)
	if (-not $Game.Process.WaitForExit($Left)) {
		Write-Output "$($Game.Part): RTS_SHIELD_RAIL_HARVEST_CART runner timeout, killing the game"
		Stop-Process -Id $Game.Process.Id -Force
	}
	Write-Output "== $($Game.Part) LOG $($Game.Log)"
	Select-String -Path $Game.Log -Pattern 'RTS_SHIELD_RAIL_HARVEST_CART' | ForEach-Object { $_.Line }
	if (-not (Select-String -Path $Game.Log -Pattern 'RTS_SHIELD_RAIL_HARVEST_CART RESULT PASS' -Quiet)) { $Failed++ }
}
exit $Failed
