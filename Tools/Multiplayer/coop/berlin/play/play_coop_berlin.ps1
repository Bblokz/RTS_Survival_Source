# Development -game, or a packaged Shipping build with -Package. Each invocation owns exactly two processes and a fresh log directory.
param(
	[int]$Width = 1280,
	[int]$Height = 720,
	[switch]$Check,
	[ValidateSet('Opening','Alarm','Relay','Grants','Supply','Loss','Win','Return','Trains','Full')][string]$Case = 'Full',
	[ValidateSet('NewToRTS','Normal','Hard','Brutal','Ironman')][string]$Difficulty = 'Normal',
	[ValidateSet('Breakthrough','Strike','Italian','GerBreakthroughDoctrine','GerStrikeDivision','GerItalianFaction')][string]$HostFaction = 'Breakthrough',
	[ValidateSet('Breakthrough','Strike','Italian','GerBreakthroughDoctrine','GerStrikeDivision','GerItalianFaction')][string]$GuestFaction = 'Strike',
	[ValidateSet('Camo','Red','Green','Purple','Orange','Teal','White')][string]$EnemyColor = 'Camo',
	[ValidateSet('Balanced','Aggressive','Defensive','Steamroller')][string]$Personality = 'Balanced',
	[ValidateRange(1,240)][int]$Minutes = 45,
	# Names of saved lobby profiles (Saved/SaveGames/LobbyProfile_<name>.sav) whose unit variants play along.
	[string]$HostProfile = '',
	[string]$GuestProfile = '',
	# A packaged Windows folder that holds the RTS_SurvivalShippingMapTests exe: play the cooked game instead of the editor.
	[string]$Package = '',
	# Play the DebugGame build, for when another session is changing the Development one. Slower, same game code.
	[switch]$DebugGame,
	# Run without sound, and draw off screen so the owner's desktop stays free.
	[switch]$OffScreen,
	[switch]$SkipOpening,
	# Passed on to both games, e.g. '-RTSFreezeStacks'.
	[string]$GameArguments = '',
	# This side plays without drawing (-nullrhi), so the other has the graphics card to itself, as on two PCs.
	# Two drawing games overfill a 12 GB card: measure frame times and camera-cut freezes this way.
	[ValidateSet('','host','guest')][string]$Blind = '',
	# Passed on to the side that draws only, together with -Blind.
	[string]$DrawnArguments = '',
	# The sound system runs on the host too, and every change of the battle music goes into both logs.
	# Nothing is heard: -deterministicaudio keeps both games away from the speakers.
	[switch]$Sound
)
$ErrorActionPreference = 'Stop'
$Root = 'D:\UE5Projects\RTS_Survival'
$Editor = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor.exe'
foreach ($Map in 'Coop_Berlin','Coop_Lobby') {
	$Path = Join-Path $Root "Content\RTS_Survival\Maps\COOP\$Map.umap"
	if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { throw "Missing $Map at $Path. Install the authored co-op map before launching." }
}
if ($DebugGame) { $Editor = Join-Path (Split-Path $Editor) 'UnrealEditor-Win64-DebugGame.exe' }
if ($Package) {
	$Editor = Join-Path $Package 'RTS_Survival\Binaries\Win64\RTS_SurvivalShippingMapTests-Win64-Shipping.exe'
}
if (-not (Test-Path -LiteralPath $Editor)) { throw "Game missing at $Editor" }
$Case = $Case.Substring(0,1).ToUpperInvariant() + $Case.Substring(1).ToLowerInvariant()
$Run = [guid]::NewGuid().ToString('N')
$Directory = Join-Path $Root "Saved\Multiplayer\berlin\play\$Run"
New-Item -ItemType Directory -Path $Directory | Out-Null
Write-Output "Berlin $Case logs in $Directory"
$Shared = @(if (-not $Package) { "`"$Root\RTS_Survival.uproject`"" }) + @('/Engine/Maps/Entry?game=/Script/RTS_Survival.RTSCoopBrowserMode',
	'-game','-RTSMatch','-CoopBerlinPlay','-RTSStartTrace',"-NetSmokeRunId=$Run","-BerlinCase=$Case",
	"-BerlinHostFaction=$HostFaction","-BerlinGuestFaction=$GuestFaction","-BerlinEnemyColor=$EnemyColor",
	"-BerlinDifficulty=$Difficulty","-BerlinPersonality=$Personality",'-RTSNetEventsOn',
	'-unattended','-nosplash','-nop4','-NoTimeouts','-NoLiveCoding','-DisablePlugins=Fab,BpGeneratorUltimate',
	'-ini:Engine:[/Script/Engine.Engine]:LocalPlayerClassName=/Script/RTS_Survival.RTSLanLocalPlayer',
	'-ini:Engine:[OnlineSubsystem]:DefaultPlatformService=NULL','-ini:Engine:[OnlineSubsystemNull]:bEnabled=true',
	'-windowed',"-ResX=$Width","-ResY=$Height",'-WinY=40','-ExecCmds="t.MaxFPS 60"')
# No -forcelogflush: a disk flush per line cost ~12 ms and froze each game for seconds while it logged a sample.
if ($OffScreen) { $Shared += '-RenderOffscreen' }
if ($GameArguments) { $Shared += $GameArguments }
if ($Sound) { $Shared += '-deterministicaudio', '-ini:Game:[/Script/RTS_Survival.RTSDynamicMusicSettings]:bLogStateChanges=True' }
# An automatic run must not be heard in the room; a person who starts this to play hears the guest.
$IsAutomatic = $Check -or $OffScreen -or $Blind -or "$GameArguments $DrawnArguments" -match '(^|\s)-nullrhi(\s|$)'
$GuestSound = @(if ($IsAutomatic -and -not $Sound) { '-nosound' })
if ($Check) { $Shared += '-CoopBerlinCheck' }
if ($SkipOpening -or $Check) { $Shared += '-BerlinSkipOpening' }

function Start-BerlinGame([string]$Side, [string[]]$Extra) {
	if ($Side -eq $Blind) { $Extra += '-nullrhi' }
	elseif ($DrawnArguments) { $Extra += $DrawnArguments }
	$Log = Join-Path $Directory "$Side.log"
	if ($Package) {
		# Each game needs its own shader cache and saves, but both hand over checks through one run folder.
		$User = "E:\RR_test\userdir_coop_$Side"
		New-Item -ItemType Directory -Force -Path "$User\Saved" | Out-Null
		if (-not (Test-Path "$User\Saved\Multiplayer")) {
			New-Item -ItemType Junction -Path "$User\Saved\Multiplayer" -Target "$Root\Saved\Multiplayer" | Out-Null
		}
		$Extra += "-UserDir=$($User -replace '\\','/')/"
	} elseif ($IsAutomatic) {
		# Games of this project share one settings file, and a test's quality or window size would stay in the owner's.
		# So an automatic run gets its own. Without a name in it the lobby would stop and ask for one.
		# A packaged game takes no such switch; its folder above holds its settings.
		$Settings = Join-Path $Directory "${Side}_settings.ini"
		Set-Content -LiteralPath $Settings -Encoding ascii -Value '[/Script/RTS_Survival.RTSGameUserSettings]', "M_PlayerName=Test $Side",
			"ResolutionSizeX=$Width", "ResolutionSizeY=$Height", '[ScalabilityGroups]', 'sg.ResolutionQuality=100',
			$('ViewDistance','AntiAliasing','Shadow','GlobalIllumination','Reflection','PostProcess','Texture','Effects','Foliage','Shading','Landscape' | ForEach-Object { "sg.${_}Quality=3" })
		$Extra += "-GameUserSettingsINI=`"$Settings`""
	}
	Start-Process -FilePath $Editor -PassThru -ArgumentList ($Shared + $Extra + @("-abslog=`"$Log`""))
}

$HostGame = $null
$GuestGame = $null
$HostLog = Join-Path $Directory 'host.log'
$Deadline = [datetime]::UtcNow.AddMinutes(10)
$Failed = $false
try {
	$HostGame = Start-BerlinGame 'host' (@('-BerlinHost','-WinX=0') + @(if (-not $Sound) { '-nosound' }) + @(if ($HostProfile) { "-RTSLobbyProfile=$HostProfile" }))
	while (-not ((Test-Path $HostLog) -and (Select-String -LiteralPath $HostLog -SimpleMatch "BERLIN_READY run=$Run" -Quiet -ErrorAction SilentlyContinue))) {
		if ($HostGame.HasExited -or [datetime]::UtcNow -gt $Deadline) { throw "Berlin lobby failed to open. See $HostLog" }
		Start-Sleep -Milliseconds 500
	}
	$GuestGame = Start-BerlinGame 'guest' (@('-BerlinGuest',"-WinX=$($Width + 10)") + $GuestSound + @(if ($GuestProfile) { "-RTSLobbyProfile=$GuestProfile" }))
	$Deadline = [datetime]::UtcNow.AddMinutes($Minutes)
	$GuestLog = Join-Path $Directory 'guest.log'
	$JoinDeadline = [datetime]::UtcNow.AddMinutes(5)
	$Joined = $false
	while (-not $HostGame.HasExited -and -not $GuestGame.HasExited -and [datetime]::UtcNow -lt $Deadline) {
		if (-not $Joined) {
			$Joined = (Test-Path $GuestLog) -and (Select-String -LiteralPath $GuestLog -SimpleMatch 'BERLIN_JOIN route=127.0.0.1:' -Quiet -ErrorAction SilentlyContinue)
			if (-not $Joined -and [datetime]::UtcNow -gt $JoinDeadline) { throw "Loopback lobby join failed. See $GuestLog" }
		}
		Start-Sleep -Milliseconds 500
	}
	if ($Check) {
		# The guest's log can run minutes behind its game; closing it early loses its last checks.
		# The host closes its session after the guest left, which took 16 s in the Supply case.
		# With the guest gone the host's match can stand still, its own exit timer too: once its checks are
		# complete it may be closed from here without failing the run.
		$GuestDone = $GuestGame.WaitForExit(240000) -and $GuestGame.ExitCode -eq 0
		if ($HostGame.WaitForExit(20000)) { $HostDone = $HostGame.ExitCode -eq 0 }
		else { $HostDone = [bool](Select-String -LiteralPath $HostLog -Pattern 'BERLIN check=complete .*result=PASS' -Quiet) }
		$Failed = -not ($GuestDone -and $HostDone)
	}
} finally {
	foreach ($Game in @($GuestGame,$HostGame)) {
		if ($Game -and -not $Game.HasExited) {
			$null = $Game.CloseMainWindow()
			# A game that is already exiting refuses Kill with "Access is denied": wait for it instead.
			if (-not $Game.WaitForExit(5000)) { try { $Game.Kill() } catch { }; [void]$Game.WaitForExit(30000) }
		}
	}
}
if ($Check) {
	& python (Join-Path $PSScriptRoot 'compare_berlin.py') $HostLog (Join-Path $Directory 'guest.log') --case $Case --run $Run
	if ($Failed -or $LASTEXITCODE -ne 0) { exit 1 }
}
exit 0
