# Hosts and joins one match on Coop_Paris in two games on this PC. The lobby switches are those of play_coop_berlin.ps1.
param(
	[ValidateSet('Win','Loss','Return','Quit','Long','Nest','NestTimes','Shaft','Held','Artery','Swallow','Play')][string]$Case = 'Win',
	[ValidateSet('test','real')][string]$Map = 'test',
	[string]$Difficulty = 'Normal',
	[ValidateRange(1,240)][int]$Minutes = 18,
	# Draw both windows; needs the graphics card slot.
	[switch]$Draw,
	# A person plays the host window: with sound there, 60 frames a second, and time enough.
	[switch]$Owner,
	[string]$Extra = '',
	# This side plays without drawing: two drawn games need 22 GB. The other side gets DrawnExtra.
	# In a Play case the match then ends as soon as one game closes.
	[ValidateSet('','host','guest')][string]$Blind = '',
	[string]$DrawnExtra = '',
	# The sound system runs on both sides, and every change of the battle music goes into both logs.
	# Nothing is heard: -deterministicaudio keeps the games away from the speakers.
	[switch]$Sound,
	# The guest leaves this often and comes back, each time after four more houses are wholly down on its screen (URuinFallProbe).
	# That probe runs on the guest only: on the host it would shoot at the ruins and end the match. The guest then has no test of its own,
	# because the test of a guest who came back ends its game.
	[ValidateRange(0,2)][int]$GuestLeaves = 0,
	[string]$HostExtra = '',
	[string]$GuestExtra = ''
)
$ErrorActionPreference = 'Stop'
$Root = 'D:\UE5Projects\RTS_Survival'
$Editor = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor.exe'
$Run = [guid]::NewGuid().ToString('N')
$Shared = @("`"$Root\RTS_Survival.uproject`"", '/Engine/Maps/Entry?game=/Script/RTS_Survival.RTSCoopBrowserMode', '-game',
	'-RTSMatch', '-CoopBerlinPlay', '-RTSParisCoop', '-RTSStartTrace', "-NetSmokeRunId=$Run", '-BerlinCase=Full',
	'-BerlinHostFaction=GerBreakthroughDoctrine', '-BerlinGuestFaction=GerStrikeDivision', '-BerlinEnemyColor=Camo',
	"-BerlinDifficulty=$Difficulty", '-BerlinPersonality=Balanced', '-RTSNetEventsOn',
	'-unattended', '-nosplash', '-nop4', '-NoTimeouts', '-NoLiveCoding', '-DisablePlugins=Fab,BpGeneratorUltimate', '-nosound',
	'-ini:Engine:[/Script/Engine.Engine]:LocalPlayerClassName=/Script/RTS_Survival.RTSLanLocalPlayer',
	'-ini:Engine:[OnlineSubsystem]:DefaultPlatformService=NULL', '-ini:Engine:[OnlineSubsystemNull]:bEnabled=true',
	'-windowed', '-ResX=1280', '-ResY=720', '-ExecCmds="t.MaxFPS 30,Log LogCoopParisGrowth Verbose"')
if ($Owner) {
	$Case = 'Play'; $Map = 'real'; $Draw = $true; $Minutes = 240
	$Shared = $Shared | Where-Object { $_ -ne '-nosound' } | ForEach-Object { $_ -replace 't.MaxFPS 30', 't.MaxFPS 60' }
}
# Two games take about 21 GB, 28 GB when one is drawn. When Windows runs out it also ends the games of others, so an automatic run gives its slot back.
$NeededGB = if ($Draw) { 45 } else { 35 }
$FreeGB = [int]((Get-CimInstance Win32_OperatingSystem).FreeVirtualMemory / 1MB)
if (-not $Owner -and $FreeGB -lt $NeededGB) { Write-Output "Only $FreeGB GB of memory to give, $NeededGB needed: not started"; exit 75 }
$Directory = Join-Path $Root "Saved\Paris\mission\play\$(Get-Date -Format 'MMdd_HHmmss')_$Case"
New-Item -ItemType Directory -Force -Path $Directory | Out-Null
if ($Case -eq 'Long') { $Minutes = 84 }
if ($Case -eq 'Nest') { $Minutes = 26 }
if ($Case -eq 'NestTimes') { $Minutes = 32 }
if ($Case -eq 'Swallow') { $Minutes = 40 }
if ($Case -eq 'Artery') { $Minutes = 45 }
$HostOnly = @(); $GuestOnly = @()
if ($GuestLeaves) { $HostOnly += "-RTSParisTest=$Case"; $GuestOnly += '-RTSRuinFall=Match', "-RTSRuinFallLeaves=$GuestLeaves" }
elseif ($Case -ne 'Play') { $Shared += "-RTSParisTest=$Case" }
if ($HostExtra) { $HostOnly += $HostExtra }
if ($GuestExtra) { $GuestOnly += $GuestExtra }
if ($Map -eq 'test') { $Shared += '-RTSParisTestMap' }
if (-not $Draw) { $Shared += '-nullrhi' }
if ($Extra) { $Shared += $Extra }
# The owner's start keeps its sound; every other run is silent.
if ($Sound -and -not $Owner) {
	$Shared = @($Shared | Where-Object { $_ -ne '-nosound' }) + '-deterministicaudio' + '-ini:Game:[/Script/RTS_Survival.RTSDynamicMusicSettings]:bLogStateChanges=True'
}

# Test matches log every hit on the growth: which unit, weapon and damage type, and from how far.
if ($Case -ne 'Play') { $Shared = $Shared | ForEach-Object { $_ -replace 'LogCoopParisGrowth Verbose', 'LogCoopParisGrowth Verbose,WAR.Death.Hurt' } }

function Start-ParisGame([string]$Side, [string[]]$More) {
	$All = $Shared + $More
	if ($Blind -and $Side -eq $Blind) { $All += '-nullrhi' }
	elseif ($DrawnExtra) { $All += $DrawnExtra }
	if (-not $Owner) {
		# Games of this project share one settings file, and a test's quality or window size would stay in the owner's.
		# So an automatic run gets its own. Without a name in it the lobby would stop and ask for one.
		$Settings = "$Directory\${Side}_settings.ini"
		Set-Content -LiteralPath $Settings -Encoding ascii -Value '[/Script/RTS_Survival.RTSGameUserSettings]', "M_PlayerName=Test $Side",
			'ResolutionSizeX=1280', 'ResolutionSizeY=720', '[ScalabilityGroups]', 'sg.ResolutionQuality=100',
			$('ViewDistance','AntiAliasing','Shadow','GlobalIllumination','Reflection','PostProcess','Texture','Effects','Foliage','Shading','Landscape' | ForEach-Object { "sg.${_}Quality=3" })
		$All += "-GameUserSettingsINI=`"$Settings`""
	}
	$Game = Start-Process -FilePath $Editor -PassThru -ArgumentList ($All + @("-abslog=`"$Directory\$Side.log`""))
	# The start of a match allows 0.3 s without an answer; builds of others on this PC would break that.
	$Game.PriorityClass = 'High'
	$Game
}
function Test-Log([string]$Side, [string]$Pattern) {
	$Log = "$Directory\$Side.log"
	(Test-Path $Log) -and [bool](Select-String -LiteralPath $Log -Pattern $Pattern -Quiet -ErrorAction SilentlyContinue)
}
$Stop = 'match start refused|Fatal error|Assertion failed|Unhandled Exception'
$Games = @()
$HasLeft = $false
$Deadline = [datetime]::UtcNow.AddMinutes($Minutes)
try {
	$Games += Start-ParisGame 'host' (@('-BerlinHost', '-WinX=0') + $HostOnly)
	while (-not (Test-Log 'host' "BERLIN_READY run=$Run")) {
		if ($Games[0].HasExited -or [datetime]::UtcNow -gt $Deadline) { throw "The lobby did not open. See $Directory" }
		Start-Sleep -Milliseconds 500
	}
	$Games += Start-ParisGame 'guest' (@('-BerlinGuest', '-WinX=1290') + $(if ($Owner) { '-nosound' } else { @() }) + $GuestOnly)
	while ([datetime]::UtcNow -lt $Deadline -and ($Games | Where-Object { -not $_.HasExited })) {
		if (-not $HasLeft -and $GuestLeaves) { $HasLeft = Test-Log 'guest' 'RUINFALL LEAVES' }
		# From then on nothing on the guest's side ends the match: a return may fail, and after 180 s the host takes over its units and plays on.
		if ($HasLeft) { if ($Games[0].HasExited -or (Test-Log 'host' 'Fatal error|Assertion failed|Unhandled Exception')) { Start-Sleep -Seconds 6; break } }
		elseif ((Test-Log 'host' $Stop) -or (Test-Log 'guest' $Stop)) { Start-Sleep -Seconds 6; break }
		# Written from outside when a test match no longer moves (Saved/Paris/mission/stall_watch.py).
		if (Test-Path -LiteralPath "$Directory\stall.flag") { Write-Output "STALLED: $(Get-Content -LiteralPath "$Directory\stall.flag")"; break }
		if ($Blind -and $Case -eq 'Play' -and ($Games | Where-Object { $_.HasExited })) { break }
		# A game needs minutes to close by itself; the verdicts are all that was wanted.
		if ($Case -ne 'Play' -and (Test-Log 'host' 'RTS_PARIS_TEST RESULT') -and ($GuestLeaves -or (Test-Log 'guest' 'RTS_PARIS_TEST RESULT'))) { Start-Sleep -Seconds $(if ($Draw) { 50 } else { 12 }); break }
		Start-Sleep -Seconds 1
	}
} finally {
	foreach ($Game in $Games) {
		if (-not $Game.HasExited) { try { $Game.Kill() } catch { }; [void]$Game.WaitForExit(20000) }
	}
}
if ($Case -eq 'Play') { exit 0 }
$Lines = Select-String -Path "$Directory\*.log" -Pattern 'RTS_PARIS_TEST|RTS_PARIS_LONG|RTS_PARIS killed|match start refused|Fatal error|Assertion failed|Coop Paris:' |
	ForEach-Object { "$($_.Filename): $($_.Line -replace '^\[[^\]]*\]\[[^\]]*\]')" }
$Lines | Select-Object -First 400 | ForEach-Object { Write-Output $_ }
$Passed = (Test-Log 'host' 'RTS_PARIS_TEST RESULT PASS') -and ($GuestLeaves -or (Test-Log 'guest' 'RTS_PARIS_TEST RESULT PASS'))
Write-Output "RESULT $(if ($Passed) { 'PASS' } else { 'FAIL' }) $Directory"
exit $(if ($Passed) { 0 } else { 1 })
