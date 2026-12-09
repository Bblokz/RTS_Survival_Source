# World map round trip for the entering division outcomes (see Source/Docs/Missions/DivisionEntry.md), headless, in a
# throwaway save slot (the real campaign save is never touched):
#   Run A: new campaign, commit an operation on a pinned mission (-RTSWorldCampaignTestLaunchPin), saved as pending.
#   Run B: load it with a simulated victory and simulated division outcomes (-RTSWorldCampaignSimulateDivisionFate);
#          the log line "RTS_DIVISION_ENTRY world map applied outcomes=N removed=M lost_entries=K" shows the result.
#   .\run_world_division_fate_roundtrip.ps1 -Pin OderWarthe -Fate Destroyed
#   .\run_world_division_fate_roundtrip.ps1 -Pin OderWarthe -Fate Losses
param(
	[string]$Pin = 'OderWarthe',
	[ValidateSet('Destroyed', 'Losses')][string]$Fate = 'Destroyed',
	[string]$SaveSlot = 'DivisionFateRoundTrip',
	[int]$TimeoutSeconds = 600
)

$Exe = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame.exe'
$Project = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject'
$Map = '/Game/RTS_Survival/Maps/Campaign/RTS_WorldCampaign'
$OutDir = 'D:\UE5Projects\RTS_Survival\Saved\DivisionEntry\roundtrip_' + (Get-Date -Format 'yyyyMMdd_HHmmss')
New-Item -ItemType Directory -Force $OutDir | Out-Null
$Tags = 'RTS_DIVISION_ENTRY|RTS_WORLDCAMPAIGN_TEST|RTS_WORLDCAMPAIGN_SUMMARY'

# Runs the game until the log shows the line, waits for the save that follows, then closes this run's own process.
function Invoke-CampaignRun([string]$Name, [string[]]$Extra, [string]$DoneLine)
{
	$Log = Join-Path $OutDir "$Name.log"
	$Arguments = @($Project, $Map, '-game', '-nullrhi', '-unattended', '-nosplash', '-NoLiveCoding',
		'-DisablePlugins=Fab,BpGeneratorUltimate', "-RTSWorldCampaignSaveSlot=$SaveSlot", "-abslog=$Log") + $Extra
	Write-Output "== $Name -> $Log"
	$Process = Start-Process -FilePath $Exe -ArgumentList $Arguments -PassThru -WindowStyle Hidden
	$Deadline = (Get-Date).AddSeconds($TimeoutSeconds)
	while (-not $Process.HasExited -and (Get-Date) -lt $Deadline)
	{
		if ((Test-Path $Log) -and (Select-String -Path $Log -Pattern $DoneLine -Quiet)) { break }
		Start-Sleep -Seconds 3
	}
	if (-not $Process.HasExited)
	{
		# The save is written right after the line; give it time before closing.
		Start-Sleep -Seconds 15
		Stop-Process -Id $Process.Id -Force
	}
	if (Test-Path $Log)
	{
		Select-String -Path $Log -Pattern $Tags | ForEach-Object { ($_.Line -replace '^.*?(RTS_)', '$1').Substring(0, [Math]::Min(260, ($_.Line -replace '^.*?(RTS_)', '$1').Length)) }
	}
}

$SaveFile = "D:\UE5Projects\RTS_Survival\Saved\SaveGames\$SaveSlot.sav"
if (Test-Path $SaveFile) { Remove-Item $SaveFile -Force }

Invoke-CampaignRun 'A_commit' @("-RTSWorldCampaignTestLaunchPin=$Pin") 'OperationCommitted'
Invoke-CampaignRun 'B_resolve' @('-RTSWorldCampaignForceLoad', '-RTSWorldCampaignSimulateResult=Victory',
	"-RTSWorldCampaignSimulateDivisionFate=$Fate") 'world map applied outcomes|OperationResolved'
