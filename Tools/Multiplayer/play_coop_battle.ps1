# Opens host and guest side by side on this PC and leaves both to the person at the keyboard: each side gets a base,
# an army and the Soviet AI of the CoopLoad case on RTS_ToCopySmall, for half an hour. The two go through the LAN
# lobby by themselves. Needs the Development editor build; close either window to end. Nothing is measured.
# Logs: Saved/Multiplayer/play/. Usage: powershell -File play_coop_battle.ps1 [-Width 1280] [-Height 720]
# -EnemyColor optionally paints the Soviet team. Without it they keep their original camo.
# -Check lets the game test selection, health bars and ability texts itself (PLAYCHECK lines); it presses abilities.
param(
	[int]$Width = 1280,
	[int]$Height = 720,
	[int]$Minutes = 31,
	[switch]$Check,
	[ValidateSet('Red', 'Green', 'Purple', 'Orange', 'Teal', 'White')]
	[string]$EnemyColor
)

$Editor = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor.exe'
$Project = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject'
$OutDir = 'D:\UE5Projects\RTS_Survival\Saved\Multiplayer\play'
$Browser = '/Engine/Maps/Entry?game=/Script/RTS_Survival.RTSCoopBrowserMode'
$RunId = [guid]::NewGuid().ToString('N')
New-Item -ItemType Directory -Force $OutDir | Out-Null

$Shared = @("`"$Project`"", $Browser, '-game', '-RTSMatch', '-M3Case=Lobby', '-FixedSeed', '-unattended', '-nosplash',
	'-nop4', '-NoTimeouts', '-DisablePlugins=Fab,BpGeneratorUltimate', '-NoLiveCoding', "-NetSmokeSeconds=$($Minutes * 60)",
	'-NetSmokeSampleDivisor=1', "-NetSmokeRunId=$RunId", '-NetSmokeCoopLoad', '-RTSNetEventsOn', '-CoopCase=CoopLoad',
	'-CoopStandaloneDrive', '-NetSmokeLive', '-NetSmokeJoinerGameController', '-NetSmokePlay', '-ExecCmds="t.MaxFPS 60"',
	'-ini:Engine:[/Script/Engine.Engine]:LocalPlayerClassName=/Script/RTS_Survival.RTSLanLocalPlayer',
	'-ini:Engine:[OnlineSubsystem]:DefaultPlatformService=NULL', '-ini:Engine:[OnlineSubsystemNull]:bEnabled=true',
	'-windowed', "-ResX=$Width", "-ResY=$Height", '-WinY=40', '-NetSmokeStartTimeout=600')
if ($Check) { $Shared += '-NetSmokePlayCheck' }
if ($EnemyColor) { $Shared += "-NetSmokeEnemyColor=$EnemyColor" }

function Start-Side([string]$Name, [string[]]$Extra)
{
	$Log = Join-Path $OutDir "$Name.log"
	Remove-Item $Log -Force -ErrorAction SilentlyContinue
	return Start-Process -FilePath $Editor -PassThru -ArgumentList ($Shared + $Extra + @("-abslog=`"$Log`""))
}

Write-Output 'Opening the host (left window)...'
# Only the guest has sound, so the two games do not talk through each other.
$HostGame = Start-Side 'host' @('-NetSmokeHost', '-WinX=0', '-nosound')
$HostLog = Join-Path $OutDir 'host.log'
while (-not $HostGame.HasExited -and -not ((Test-Path $HostLog) -and (Select-String -Path $HostLog -SimpleMatch "LOBBY_READY run=$RunId" -Quiet -ErrorAction SilentlyContinue)))
{
	Start-Sleep -Milliseconds 500
}
if ($HostGame.HasExited) { Write-Output "The host closed before the lobby opened. See $HostLog"; exit 1 }

Write-Output 'Opening the guest (right window)...'
$GuestGame = Start-Side 'guest' @('-NetSmokeClient', "-WinX=$($Width + 10)")
Write-Output 'Both join by themselves. Close either window to stop.'
$HostGame.WaitForExit()
$GuestGame.WaitForExit()
