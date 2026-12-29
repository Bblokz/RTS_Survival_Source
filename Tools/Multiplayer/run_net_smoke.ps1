# Two-process net smoke test (Docs/Multiplayer/NetSmokeHarness_ClientGates_Phase2Step1_Multiplayer.md): starts a
# headless listen-server host on a map and, once the host logs that it listens, a headless client that joins it over
# loopback. Both log RTS_NET_SMOKE lines (URTSNetSmokeSubsystem) for -Seconds seconds and quit by themselves.
# Output in Saved/Multiplayer/<Label>/: host.log, client.log, results.txt (the RTS_NET_SMOKE lines of both, prefixed
# host: / client:), errors_host.txt and errors_client.txt (error texts grouped and counted) and compare.txt (what
# differs between the two, from compare_net_smoke.py).
# Usage: powershell -File run_net_smoke.ps1 -Label step1 [-Seconds 60] [-Map /Game/...] [-SampleDivisor 1]
#        [-DriveFight [-RenderFight]] [-ClientRendered] [-JoinerGameController] [-ExtraHostFlags Flag1,Flag2] [-ExtraClientFlags Flag1]
#        [-DriveVehicles [-DriveAircraft] [-NoAttachCase] [-DriveRemovals]] [-DriveSquads [-DriveTeamWeapon] [-DriveHideShow]]
#        [-NoAsyncClassLoad] [-NoClassRecords] [-NoEngineAsyncLoad]
# -M3Case Standard runs the mandatory barrier on existing drives. Start holds the client, StartHost the host.
# Lobby and LobbyBadHash launch a browser on LOBBY_READY and use real LAN discovery.
# Slots, SlotsCamo and SlotsOff check the admitted viewer, ownership, traces and paint after release.
# StartOff verifies events-off readiness. StartBad<Field> is a separate expected-refusal run.
# -DriveVehicles: the host spawns vehicles during the match and drives them up and down lanes; the run then also
# needs the vehicle checks of compare_net_smoke.py (state_runtime_vehicles_arrive, state_vehicle_position_cm,
# state_movement_bytes, state_no_engine_movement, state_render_delay_ms, state_detach_reaches_client). Use
# -Seconds 90 or more so the vehicles drive for a while.
# -DriveAircraft adds one aircraft that is only spawned, not flown.
# -NoAttachCase leaves out the vehicle that is hung on another one for 5 s, and state_detach_reaches_client.
# -DriveSquads: the host spawns infantry squads for player 1 and 2 during the match, marches them up and down
# lanes and kills one soldier; the run then also needs the squad checks of compare_net_smoke_squads.py
# (state_squads_arrive, state_soldiers_match_roster, state_soldier_position_cm,
# state_soldiers_not_engine_replicated, state_soldier_bytes, state_client_view_reaches_host,
# state_soldiers_in_client_view_not_throttled, state_host_presentation_follows_host_view,
# state_soldier_enters_view_cm). Use -Seconds 90 or more. The client puts its camera above the squad
# far from the host's camera and moves it once, 22 s later, above a squad beside the host's camera. With -ExtraHostFlags RTSNetNoClientView the host does not give the client's view to its
# optimizer: state_soldier_position_cm and state_soldiers_in_client_view_not_throttled must then fail.
# -DriveTeamWeapon adds one team weapon squad that only stands.
# -DriveHideShow (with -DriveSquads): the host hides one soldier of its standing squad for 2 s and shows it again;
# the run then also needs state_soldier_shown_again (compare_net_smoke_squads.py).
# -DriveRemovals (with -DriveVehicles): the host destroys its spare vehicle at 14 s.
# At 30 s it kills one map expansion with a fatal hit and destroys one standalone turret and one
# pickup of the map when it has them; the run then also needs state_removed_actors_gone
# (compare_net_smoke_runtime.py). Every run needs state_client_longest_frame_ms, and a run with a drive
# state_runtime_actors_arrive.
# -DriveRuntimeActors: 10 s into its run the host makes, through the game's own code, an expansion built over 12 s,
# one that stands at once, a standalone turret, a mine, a field construction, a trench, a barrier line, a supply
# crate, a parachuted crate and a vehicle (what it has no class for is skipped and logged as RTDRIVE step=skipped),
# 25 s in kills the vehicle with a fatal hit and 45 s in destroys the turret, the mine, the field construction, the
# trench and the crate. The run then also needs the eight state_rtactors_* checks of
# compare_net_smoke_runtime_actors.py (report in compare_runtime_actors.txt). Use -Seconds 75 or more.
# -DrivePackUp also packs the second expansion up at 45 s.
# -NoAsyncClassLoad gives both processes -RTSNetNoAsyncClassLoad: the engine loads the class of an arriving actor
# on the spot, as it did before, and the client loads no class ahead. state_client_longest_frame_ms must then fail
# in a run with -DriveVehicles.
# The two halves of that apart: -NoClassRecords gives both -RTSNetNoClassRecords (the client loads no class ahead;
# the engine still loads the class of an arriving actor in the background), -NoEngineAsyncLoad gives both
# -RTSNetNoEngineAsyncLoad (the engine loads on the spot; the client still loads the classes it is told of ahead).
# Every run logs LogNetPackageMap at Log, so client.log names each class the engine loaded in the background; the
# frame check counts those lines (engine_async_load_lines).
# -DriveScale: the movement stream at match scale (RTSNetSmokeScaleDrive.h). The host spawns -ScaleSoldiers (300)
# soldiers in squads and -ScaleVehicles (60) vehicles, three quarters on the client's screen and one quarter far
# from every camera, marches them for -ScaleMarchSeconds (45) with a new order per unit every 5 s and one order
# to all in the same frame, then lets them stand. Run it alone (no other drive) with -Seconds 110 or more: the
# march ends about 75 s after the client joined and the units must then stand for 10 s. The run
# then also needs state_scale_bytes, state_scale_position_cm, state_scale_send_age_ms, state_host_net_cost_ms and
# state_scale_idle_cost (compare_net_smoke_scale.py).
# -MovementBudget N (bytes a second, host): -RTSNetMovementBudget=N, the movement budget per client instead of
# 60000. With -DriveScale and a budget under what the force asks for (about 25000) the run also needs
# state_scale_even_degradation. -TotalBudget N: -RTSNetMoveBudget=N, the budget for everything (90000).
# -FixedRenderDelay: the client keeps its render delay at 0.1 s whatever the line does (-RTSNetFixedRenderDelay).
# A bad line. The engine's packet emulation works on the packets a process SENDS, so each side gets its own:
# -HostPkt and -ClientPkt take names without the Pkt, separated by commas: -HostPkt Loss=5,Lag=50 gives the host
# -PktLoss=5 -PktLag=50. Names: Loss (percent), Lag (ms), LagVariance (ms, with Lag: each packet Lag +- that; the
# engine still releases them in the order sent), LagMin and LagMax (ms, even between them), Order=1 (packets
# held and released in another order), Dup (percent, only without Lag and Order), Jitter (ms, with LagMin),
# IncomingLoss, IncomingLagMin, IncomingLagMax. Lag, Order and Jitter exclude each other in the engine; Loss goes
# with each. -BadLine NAME sets both sides alike: loss2, loss5, loss10, lag50, lag150 (ms one way), jitter
# (80 +- 40 ms), order, dup (10%), bad (5% loss, 100 +- 50 ms). The comparison reads what the engine says it took
# ("PktLoss set to 5" in the logs) and moves the bounds of the checks by it, naming each move in the check's line.
# Not in Shipping builds: the engine compiles the emulation out there.
# Extra flags are one text: names separated by commas, no spaces, each without its leading dash (PowerShell would
# read a dashed value as a parameter). A flag with a value is written Name=Value.
# Only the two processes this script started, and what those started, are ever stopped.
# PASS (exit code 0) means: both sides ran to their RESULT line with no failed check and exit code 0, the client
# logged a digest for nearly every second, the host saw units and the state channel checks that
# compare_net_smoke.py judges from both logs passed (state_pawns_arrive, state_clock_within_ms,
# state_ack_round_trip, state_client_longest_frame_ms, and those of the drives that were asked for; without python
# they are not judged and the run fails). It does not mean the client's view
# is right: that is what the numbers in compare.txt say.
param(
	[Parameter(Mandatory = $true)][string]$Label,
	[int]$Seconds = 60,
	[ValidateSet('Standard','Start','StartHost','StartOff','StartBadProtocol','StartBadFormat','StartBadMapCount',
		'StartBadChecksum','StartBadMissingClass','StartBadClock','StartBadEventMode',
		'Lobby','LobbyBadHash','Slots','SlotsCamo','SlotsOff','OrderGuard','OwnerWire','Orders','Owner','Vision',
		'CoopStart','CoopAlarm','CoopMission','CoopMissionLoss','CoopSupply','CoopSkip','CoopResume','CoopLoad',
		'OrdersLive','OwnerLive','VisionLive','ResumeProcess','ResumeTakeover',
		'Resume','ResumeRetry','ResumeRepair','ResumeTimeout','ResumeEnd','ResumeRepeat','ResumeScale')][string]$M3Case = 'Standard',
	[string]$Map = '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall',
	# A unit is in the per-second sample when the checksum of its key is a multiple of this; 1 = every unit.
	[int]$SampleDivisor = 1,
	# Seconds the host may take to load the map and start the match.
	[int]$HostReadySeconds = 300,
	# Seconds the client may take to load the map and join, on top of -Seconds.
	[int]$ClientJoinSeconds = 300,
	# Render the client offscreen for non-fight drives.
	[switch]$ClientRendered,
	# Joining players keep the game's own controller class on the host instead of a plain spectator controller.
	[switch]$JoinerGameController,
	# The host spawns and drives vehicles during the match; adds the four vehicle checks to what must pass.
	[switch]$DriveVehicles,
	# M2 ev_core
	[switch]$DriveEvents,
	# M2 ev_fight begin
	[switch]$DriveFight,
	[switch]$RenderFight,
	# M2 ev_fight end
	[ValidateRange(1,60)][int]$EventsPerSecond = 20,
	[switch]$DriveAircraft,
	[switch]$NoAttachCase,
	[switch]$DriveSquads,
	[switch]$DriveTeamWeapon,
	[switch]$DriveHideShow,
	[switch]$DriveRemovals,
	[switch]$DrivePools,
	[switch]$DriveRuntimeActors,
	[switch]$DrivePackUp,
	[switch]$NoAsyncClassLoad,
	[switch]$NoClassRecords,
	[switch]$NoEngineAsyncLoad,
	[switch]$DriveScale,
	[int]$ScaleSoldiers = 300,
	[int]$ScaleVehicles = 60,
	[int]$ScaleMarchSeconds = 45,
	[int]$MovementBudget = 0,
	[int]$TotalBudget = 0,
	[switch]$FixedRenderDelay,
	[string]$HostPkt = '',
	[string]$ClientPkt = '',
	[ValidateSet('', 'loss2', 'loss5', 'loss10', 'lag50', 'lag150', 'jitter', 'order', 'dup', 'bad')][string]$BadLine = '',
	[string]$ExtraHostFlags = '',
	[string]$ExtraClientFlags = '',
	[string]$Editor = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
)

$Project = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject'
$OutDir = "D:\UE5Projects\RTS_Survival\Saved\Multiplayer\$Label"
$HostLog = Join-Path $OutDir 'host.log'
$ClientLog = Join-Path $OutDir 'client.log'
$ResultsFile = Join-Path $OutDir 'results.txt'
$Marker = 'RTS_NET_SMOKE '
# Both processes echo this in the lines the script waits for, so a line of another run is never taken for its own.
$RunId = [guid]::NewGuid().ToString('N')
if ($M3Case -eq 'Slots') {
    # The live paint assertions require both the replicated vehicle and the infantry puppets.
    $DriveVehicles = $true
    $DriveSquads = $true
}
$CoopCase = ''
if ($M3Case.StartsWith('Coop')) {
	$CoopCase = $M3Case
	$M3Case = if ($CoopCase -eq 'CoopResume') { 'ResumeProcess' } else { 'Lobby' }
	$JoinerGameController = $true
}
$LobbyCase = $M3Case -in @('Lobby','LobbyBadHash')
$ResumeCase = $M3Case.StartsWith('Resume')
$LobbyCase = $LobbyCase -or $ResumeCase
$ProcessCase = $M3Case -in @('ResumeProcess','ResumeTakeover')
$Takeover = $M3Case -eq 'ResumeTakeover'
$LiveCase = $ProcessCase -or $M3Case -in @('OrdersLive','OwnerLive','VisionLive')
$DropConfirmed = $false
$Restarted = $false
$ReturnLog = Join-Path $OutDir 'client-return.log'
$DropFile = Join-Path $OutDir 'process.txt'
if ($LiveCase -and $M3Case -ne 'VisionLive') { $JoinerGameController = $true }
$ResumeAllowance = if ($M3Case -eq 'ResumeRepeat') { 540 } elseif ($M3Case -in @('ResumeTimeout','ResumeEnd')) { 360 } elseif ($ResumeCase) { 180 } else { 0 }
$Refusal = $M3Case.StartsWith('StartBad') -or $M3Case -eq 'LobbyBadHash'
if ($Refusal -and ($DriveVehicles -or $DriveSquads -or $DriveScale -or $DriveFight -or $DriveEvents -or $DrivePools -or $DriveRuntimeActors)) {
	throw "A refusal case cannot run a gameplay drive."
}
# The engine needs this long to boot before the host's own start timeout begins to count.
$EngineBootSeconds = 120

New-Item -ItemType Directory -Force $OutDir | Out-Null
# A file of an earlier run with the same label must not be read as this run's. One that cannot be deleted is
# still held by a process of that run.
foreach ($Old in @('host.log', 'client.log', 'client-first.log', 'client-return.log', 'process.txt', 'results.txt', 'errors_host.txt', 'errors_client.txt', 'compare.txt'))
{
	$OldPath = Join-Path $OutDir $Old
	if (-not (Test-Path $OldPath)) { continue }
	Remove-Item $OldPath -Force -ErrorAction SilentlyContinue
	if (Test-Path $OldPath)
	{
		Write-Output "RTS_NET_SMOKE RUNNER RESULT FAIL reasons=old_file_in_use file=$OldPath (a process of an earlier run with this label still holds it; end it or use another -Label)"
		exit 2
	}
}

function Get-FreeUdpPort
{
	# The system hands out a port nobody holds; it is free again when the socket closes. The host is told to
	# listen on it. Read the actual endpoint from the engine log.
	$Endpoint = New-Object System.Net.IPEndPoint ([System.Net.IPAddress]::Loopback, 0)
	$Udp = New-Object System.Net.Sockets.UdpClient $Endpoint
	$Port = $Udp.Client.LocalEndPoint.Port
	$Udp.Close()
	return $Port
}

function Get-PktFlags([string]$Settings)
{
	# 'Loss=5,Lag=50' -> -PktLoss=5 -PktLag=50
	# An unquoted Loss=5,Lag=50 reaches a text parameter as 'Loss=5 Lag=50': both separators are taken.
	return @($Settings -split '[, ]' | ForEach-Object { $_.Trim() } | Where-Object { $_ -ne '' } |
		ForEach-Object { "-Pkt$_" })
}

function Get-SmokeLines([string]$Log)
{
	if (-not (Test-Path $Log)) { return @() }
	# Case sensitive: the log category spells it LogRTSNetSmoke. The timestamp and the category are cut.
	return @(Select-String -Path $Log -CaseSensitive -SimpleMatch $Marker |
		ForEach-Object { $_.Line.Substring($_.Line.IndexOf($Marker)) })
}

function Get-ResultLine([string]$Log)
{
	return Get-SmokeLines $Log | Where-Object { $_ -match "^RTS_NET_SMOKE RESULT \w+ run=$RunId " } |
		Select-Object -Last 1
}

function Get-Field([string]$Line, [string]$Name)
{
	if ($Line -match "(?:^| )$Name=(-?\d+)") { return [int]$Matches[1] }
	return -1
}

function Get-ErrorKinds([string]$Log)
{
	if (-not (Test-Path $Log)) { return @() }
	# Numbers are replaced so that the same error of two units counts as one kind.
	return @(Select-String -Path $Log -Pattern 'Message dialog closed.*text: (.*)$', '\]Log\w+: Error: (.*)$' |
		ForEach-Object { $_.Matches[0].Groups[1].Value -replace '\d+', 'N' } | Group-Object |
		Sort-Object -Property @{ Expression = 'Count'; Descending = $true }, Name |
		ForEach-Object { '{0,6} {1}' -f $_.Count, $_.Name })
}

function Start-SmokeProcess([string[]]$Arguments)
{
	$Process = Start-Process -FilePath $Editor -ArgumentList $Arguments -PassThru -WindowStyle Hidden
	# Reading the handle now keeps the exit code readable after the process has ended.
	$null = $Process.Handle
	return $Process
}

function Stop-SmokeProcessTree([string]$Name, $Process)
{
	# Only a process this script started, with whatever that process started itself.
	if ($null -eq $Process -or $Process.HasExited) { return $false }
	Write-Host "Stopping $Name process $($Process.Id) and its child processes"
	& taskkill.exe /PID $Process.Id /T /F | Out-Null
	$Process.WaitForExit(10000) | Out-Null
	return $true
}

function Get-ExtraFlags([string]$Text)
{
	return @($Text -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_ -ne '' } | ForEach-Object { "-$_" })
}

# M2 ev_fight begin
if ($RenderFight -and -not $DriveFight) { throw "-RenderFight requires -DriveFight" }
if ($DriveFight)
{
	if ($DriveEvents -or $DriveScale) { throw 'Run -DriveFight separately from -DriveScale and -DriveEvents' }
	# Both peers need a full 129 s on the render clock, including the final sample.
	if ($Seconds -lt 131) {
		Write-Output "DriveFight extends the process window from $Seconds to 131 seconds including the three possible pose follow-ups."
		$Seconds = 131
	}
	$FightFlags = 'RTSNetEventsOn,NetSmokeDriveFight,RTSNetTeamWeaponGuns'
	$ExtraHostFlags = "$FightFlags,NetSmokeScaleSoldiers=$ScaleSoldiers,NetSmokeScaleVehicles=$ScaleVehicles,$ExtraHostFlags"
	$ExtraClientFlags = "$FightFlags,$ExtraClientFlags"
}
# M2 ev_fight end
# M2 ev_core begin. Reuse the vehicle drive without requiring its clean-line motion thresholds on loss10.
if ($DriveEvents)
{
	$ExtraHostFlags = "NetSmokeDriveEvents,NetSmokeEventsPerSecond=$EventsPerSecond,NetSmokeDriveVehicles,NetSmokeNoAttachCase,$ExtraHostFlags"
	$ExtraClientFlags = "NetSmokeDriveEvents,$ExtraClientFlags"
}
# M2 ev_core end
# The host refuses a guest with another number than the one in the code.
$Protocol = [regex]::Match((Get-Content -Raw "$PSScriptRoot/../../RTS_Survival/Game/Net/State/RTSNetMoveEntry.h"), "CurrentProtocolVersion\s*=\s*(\d+)").Groups[1].Value
$RequestedPort = Get-FreeUdpPort
$SharedArguments = @('-game', '-RTSMatch', "-M3Case=$M3Case", '-FixedSeed', '-unattended', '-nosound', '-nosplash', '-nop4', '-NoTimeouts', '-multihome=127.0.0.1',
	'-DisablePlugins=Fab,BpGeneratorUltimate', '-NoLiveCoding', "-NetSmokeSeconds=$Seconds",
	"-NetSmokeSampleDivisor=$SampleDivisor", "-NetSmokeRunId=$RunId", '-LogCmds="LogNetPackageMap Log"')

# Only dedicated M3 scenarios target 60 Hz. Standard retains the uncapped M1/M2 baseline.
if ($CoopCase -eq 'CoopLoad') {
	$SharedArguments += @('-NetSmokeCoopLoad','-RTSNetEventsOn')
}
if ($CoopCase) {
	$SharedArguments += "-CoopCase=$CoopCase"
	if (-not $ProcessCase) { $SharedArguments += @('-CoopStandaloneDrive','-NetSmokeLive') }
}
if ($LiveCase) { $SharedArguments += '-NetSmokeLive' }
if ($Takeover) { $SharedArguments += '-NetSmokeShortReturn' }
if ($M3Case -eq 'Orders') { $SharedArguments += '-RTSLogPlayerCommands' }
if ($JoinerGameController) { $SharedArguments += '-NetSmokeJoinerGameController' }
if ($M3Case -ne 'Standard') { $SharedArguments += '-ExecCmds="t.MaxFPS 60"' }
if ($LobbyCase) {
	$Browser = '/Engine/Maps/Entry?game=/Script/RTS_Survival.RTSCoopBrowserMode'
	$SharedArguments = @($SharedArguments | Where-Object { $_ -notlike '-multihome=*' })
	$SharedArguments += @('-ini:Engine:[/Script/Engine.Engine]:LocalPlayerClassName=/Script/RTS_Survival.RTSLanLocalPlayer',
		'-ini:Engine:[OnlineSubsystem]:DefaultPlatformService=NULL','-ini:Engine:[OnlineSubsystemNull]:bEnabled=true')
}

# M2 ev_fight audio begin
if ($DriveFight -or $CoopCase -eq 'CoopLoad') { $SharedArguments = @($SharedArguments | Where-Object { $_ -ne '-nosound' }) }
# M2 ev_fight audio end

# Both sides or neither: a host that marks the classes a bunch needs and a client that does not wait for them
# (or the other way round) do not go together.
if ($M3Case -in @('StartOff','SlotsOff')) { $SharedArguments += '-RTSNetEventsOff' }
if ($DrivePools) { $SharedArguments += '-NetSmokeDrivePools' }
if ($NoAsyncClassLoad) { $SharedArguments += '-RTSNetNoAsyncClassLoad' }
if ($NoClassRecords) { $SharedArguments += '-RTSNetNoClassRecords' }
if ($NoEngineAsyncLoad) { $SharedArguments += '-RTSNetNoEngineAsyncLoad' }

# In headless fights both armies use the host CPU visibility grid instead of GPU fog readback.
$HostRenderer = if ($DriveFight -and -not $RenderFight) { @('-nullrhi', '-HostVisibilityGrid', '-HostVisibilityHumanSlot=2') } elseif ($RenderFight) { @('-RenderOffscreen') } else { @('-nullrhi') }
$HostArguments = @("`"$Project`"", "${Map}?listen?game=/Script/RTS_Survival.RTSMatchGameMode") + $SharedArguments + $HostRenderer + @("-port=$RequestedPort",
	'-windowed', '-ResX=640', '-ResY=360', '-NetSmokeHost', "-NetSmokeStartTimeout=$HostReadySeconds",
	"-abslog=`"$HostLog`"")
if ($DriveVehicles -and $DriveRemovals) { $HostArguments += '-NetSmokeDriveRemovals' }
if ($DriveRuntimeActors) { $HostArguments += '-NetSmokeDriveRuntimeActors' }
if ($DriveRuntimeActors -and $DrivePackUp) { $HostArguments += '-NetSmokeDrivePackUp' }
if ($DriveVehicles) { $HostArguments += '-NetSmokeDriveVehicles' }
if ($DriveVehicles -and $DriveAircraft) { $HostArguments += '-NetSmokeDriveAircraft' }
if ($DriveVehicles -and $NoAttachCase) { $HostArguments += '-NetSmokeNoAttachCase' }
# The client gets the squad switch too: it writes its squad and puppet lines only with it.
if ($DriveSquads) { $SharedArguments += '-NetSmokeDriveSquads'; $HostArguments += '-NetSmokeDriveSquads' }
if ($DriveSquads -and $DriveTeamWeapon) { $HostArguments += '-NetSmokeDriveTeamWeapon' }
if ($DriveSquads -and $DriveHideShow) { $HostArguments += '-NetSmokeDriveHideShow' }
# The client gets the scale switch too: it puts its camera above the units and writes its lines only with it.
if ($DriveScale)
{
	$SharedArguments += '-NetSmokeDriveScale'
	$HostArguments += @('-NetSmokeDriveScale', "-NetSmokeScaleSoldiers=$ScaleSoldiers",
		"-NetSmokeScaleVehicles=$ScaleVehicles", "-NetSmokeScaleMarchSeconds=$ScaleMarchSeconds")
}
if ($MovementBudget -gt 0) { $HostArguments += "-RTSNetMovementBudget=$MovementBudget" }
if ($TotalBudget -gt 0) { $HostArguments += "-RTSNetMoveBudget=$TotalBudget" }
if ($FixedRenderDelay) { $SharedArguments += '-RTSNetFixedRenderDelay' }
$BadLines = @{ 'loss2' = 'Loss=2'; 'loss5' = 'Loss=5'; 'loss10' = 'Loss=10'; 'lag50' = 'Lag=50'; 'lag150' = 'Lag=150';
	'jitter' = 'Lag=80,LagVariance=40'; 'order' = 'Order=1'; 'dup' = 'Dup=10'; 'bad' = 'Loss=5,Lag=100,LagVariance=50' }
if ($BadLine -ne '')
{
	$HostPkt = (@($BadLines[$BadLine], $HostPkt) | Where-Object { $_ -ne '' }) -join ','
	$ClientPkt = (@($BadLines[$BadLine], $ClientPkt) | Where-Object { $_ -ne '' }) -join ','
}
# Never in the shared arguments: each process emulates the line of the packets it sends.
$HostArguments += Get-PktFlags $HostPkt
$ClientPktFlags = Get-PktFlags $ClientPkt
$HostArguments += Get-ExtraFlags $ExtraHostFlags

$Started = Get-Date
$HostProcess = $null
$ClientProcess = $null
$Port = 0
$HostReadySecondsTaken = 0
$Stopped = @()
try
{
	Write-Output "== host -> $HostLog (asked for port $RequestedPort, run $RunId)"
	$LobbyListening = $false
	if ($LobbyCase) { $HostArguments[1] = $Browser }
	$HostProcess = Start-SmokeProcess $HostArguments

	# The host logs HOST_LISTENING as soon as pre-play admission opens. Its own start timeout
	# ends first: this deadline only catches a host that hangs.
	$Deadline = (Get-Date).AddSeconds($HostReadySeconds + $EngineBootSeconds)
	while ((Get-Date) -lt $Deadline -and -not $HostProcess.HasExited -and $Port -eq 0 -and -not $LobbyListening)
	{
		Start-Sleep -Milliseconds 100
		if ($LobbyCase) {
			$LobbyListening = [bool](Get-SmokeLines $HostLog | Where-Object { $_ -match "LOBBY_READY run=$RunId$" })
			continue
		}
		$Listening = Get-SmokeLines $HostLog | Where-Object { $_ -match "HOST_LISTENING run=$RunId " } |
			Select-Object -First 1
		if (-not $Listening) { continue }
		$EngineLine = Select-String -Path $HostLog -Pattern 'IpNetDriver listening on port (\d+)' | Select-Object -Last 1
		if ($EngineLine) { $Port = [int]$EngineLine.Matches[0].Groups[1].Value }
	}
	$HostReadySecondsTaken = [int]((Get-Date) - $Started).TotalSeconds

	if ($LobbyListening -or $Port -gt 0)
	{
		$ClientRenderer = if ($RenderFight -or ($ClientRendered -and -not $DriveFight)) { @('-RenderOffscreen', '-windowed', '-ResX=640', '-ResY=360') } else { @('-nullrhi') }
		$ClientArguments = @("`"$Project`"", "127.0.0.1:${Port}?RTSRun=${RunId}?RTSProtocol=${Protocol}") + $SharedArguments + $ClientRenderer +
			@('-NetSmokeClient', "-NetSmokeStartTimeout=$ClientJoinSeconds", "-abslog=`"$ClientLog`"")
		$ClientArguments += $ClientPktFlags
		$ClientArguments += Get-ExtraFlags $ExtraClientFlags
		Write-Output "== client -> $ClientLog (host port $Port, host ready after $HostReadySecondsTaken s)"
		if ($LobbyCase) { $ClientArguments[1] = $Browser }
		$FirstArguments = $ClientArguments
		if ($ProcessCase) { $FirstArguments += '-NetSmokeFirstGuest' }
		$ClientProcess = Start-SmokeProcess $FirstArguments

		# Both end themselves after their RESULT line; the deadline only catches a process that hangs.
		$Deadline = (Get-Date).AddSeconds($EngineBootSeconds + $ClientJoinSeconds + $Seconds + $ResumeAllowance + 60)
		while ((Get-Date) -lt $Deadline -and -not ($HostProcess.HasExited -and $ClientProcess.HasExited))
		{
			if ($ProcessCase -and -not $DropConfirmed -and -not $ClientProcess.HasExited -and
				(Select-String -Path $HostLog -SimpleMatch 'RTS_NET_SMOKE LIVE kill ' -Quiet) -and
				(Select-String -Path $ClientLog -SimpleMatch 'RTS_NET_SMOKE LIVE initial ' -Quiet))
			{
				$FirstPid = $ClientProcess.Id
				$KillTime = [DateTime]::UtcNow.Ticks
				$DropConfirmed = (Stop-SmokeProcessTree 'first guest' $ClientProcess) -and $ClientProcess.HasExited
				if (-not $DropConfirmed) { throw 'First guest did not exit' }
				"run=$RunId pid=$FirstPid utc=$KillTime" | Set-Content -Encoding ascii $DropFile
			}
			if ($DropConfirmed -and -not $Takeover -and -not $Restarted -and
				(Select-String -Path $HostLog -SimpleMatch 'RTS_NET_SMOKE LIVE paused ' -Quiet))
			{
				$RestartArgs = @($ClientArguments | Where-Object { $_ -notlike '-abslog=*' })
				$RestartArgs += @('-NetSmokeRecover', "-abslog=`"$ReturnLog`"")
				$ClientProcess = Start-SmokeProcess $RestartArgs
				$Restarted = $true
				"replacement=$($ClientProcess.Id)" | Add-Content -Encoding ascii $DropFile
			}
			Start-Sleep -Milliseconds 500
		}
	}
	else
	{
		Write-Output "== no client started: the host did not signal admission in time (host exited: $($HostProcess.HasExited))"
	}
}
finally
{
	# Also reached when the script is interrupted or fails: a process left alive would keep the editor DLL locked
	# for the next build and hold this label's log files.
	if (Stop-SmokeProcessTree 'host' $HostProcess) { $Stopped += 'host' }
	if (Stop-SmokeProcessTree 'client' $ClientProcess) { $Stopped += 'client' }
}

if ($Restarted -and (Test-Path $ReturnLog)) {
	[IO.File]::Copy($ClientLog, (Join-Path $OutDir 'client-first.log'))
	[IO.File]::AppendAllText($ClientLog, [Environment]::NewLine + [IO.File]::ReadAllText($ReturnLog))
}
$HostLines = @(Get-SmokeLines $HostLog)
$ClientLines = @(Get-SmokeLines $ClientLog)
@($HostLines | ForEach-Object { "host: $_" }) + @($ClientLines | ForEach-Object { "client: $_" }) |
	Set-Content -Encoding utf8 $ResultsFile
Get-ErrorKinds $HostLog | Set-Content -Encoding utf8 (Join-Path $OutDir 'errors_host.txt')
Get-ErrorKinds $ClientLog | Set-Content -Encoding utf8 (Join-Path $OutDir 'errors_client.txt')

$HostResult = Get-ResultLine $HostLog
$ClientResult = Get-ResultLine $ClientLog
$HostExit = if ($null -ne $HostProcess) { $HostProcess.ExitCode } else { 'not_started' }
$ClientExit = if ($null -ne $ClientProcess) { $ClientProcess.ExitCode } else { 'not_started' }
$TotalSeconds = [int]((Get-Date) - $Started).TotalSeconds

Write-Output ''
Write-Output "-- host: $($HostLines.Count) lines, exit=$HostExit"
$HostLines | Where-Object { $_ -notmatch '^RTS_NET_SMOKE (PERF|UNIT|COUNT|DIGEST|CLASS|STATE|TRACK|MOVE|MOVEWHY|SQUAD|SOLDIERS|SQUADS|VIEW|FRAME|WORLD|SCALE|SCHED|COST|STRACK|RTACTOR|RTACTORS) ' } | ForEach-Object { "    $_" }
Write-Output "-- client: $($ClientLines.Count) lines, exit=$ClientExit"
$ClientLines | Where-Object { $_ -notmatch '^RTS_NET_SMOKE (PERF|UNIT|COUNT|DIGEST|CLASS|STATE|TRACK|MOVE|MOVEWHY|SQUAD|SOLDIERS|SQUADS|VIEW|FRAME|WORLD|SCALE|SCHED|COST|STRACK|RTACTOR|RTACTORS) ' } | ForEach-Object { "    $_" }

$Compare = Join-Path $PSScriptRoot 'compare_net_smoke.py'
# The state channel checks need the lines of both sides: the comparison judges them, one line each.
$StateCheckNames = @('state_pool_crystals', 'state_pawns_arrive', 'state_clock_within_ms', 'state_ack_round_trip',
	'state_client_longest_frame_ms')
# The drives stand on a site chosen over the whole map, with the host's camera on it (RTSNetSmokeDriveSite.h).
if ($DriveVehicles -or $DriveSquads -or $DriveScale -or $CoopCase -or $LiveCase) { $StateCheckNames += 'state_drive_site' }
if ($DriveVehicles -or $DriveSquads -or $DriveScale -or $DriveFight -or $DriveEvents -or $LiveCase -or $CoopCase -eq 'CoopLoad') {
	$StateCheckNames += 'state_runtime_actors_arrive'
}
if ($DriveVehicles -and $DriveRemovals) { $StateCheckNames += 'state_removed_actors_gone' }
if ($DriveRuntimeActors)
{
	$StateCheckNames += @('state_rtactors_appear', 'state_rtactors_state_follows', 'state_rtactors_construction_seen',
		'state_rtactors_removed', 'state_rtactors_nothing_extra', 'state_rtactors_client_clean', 'state_rtactors_no_copy_gameplay', 'state_rtactors_bytes')
}
if ($DriveVehicles)
{
	$StateCheckNames += @('state_runtime_vehicles_arrive', 'state_vehicle_position_cm', 'state_movement_bytes',
		'state_no_engine_movement', 'state_render_delay_ms')
	if (-not $NoAttachCase) { $StateCheckNames += 'state_detach_reaches_client' }
}
if ($DriveSquads)
{
	$StateCheckNames += @('state_squads_arrive', 'state_soldiers_match_roster', 'state_soldier_position_cm',
		'state_soldiers_not_engine_replicated', 'state_soldier_bytes', 'state_client_view_reaches_host',
		'state_soldiers_in_client_view_not_throttled', 'state_host_presentation_follows_host_view',
		'state_soldier_enters_view_cm')
	if ($DriveHideShow) { $StateCheckNames += 'state_soldier_shown_again' }
}
if ($DriveScale)
{
	$StateCheckNames += @('state_scale_bytes', 'state_scale_position_cm', 'state_scale_send_age_ms',
		'state_host_net_cost_ms', 'state_scale_idle_cost')
	# Under what 360 units on the move ask for (about 25000 B/s): the shortage must be shared out evenly.
	if ($MovementBudget -gt 0 -and $MovementBudget -lt 20000) { $StateCheckNames += 'state_scale_even_degradation' }
}
$StateCheckLines = @()
$Python = Get-Command python -ErrorAction SilentlyContinue
if (-not $Refusal -and $null -ne $Python -and (Test-Path $Compare) -and $HostLines.Count -gt 0)
{
	Write-Output ''
	$CompareOutput = @(& $Python.Source $Compare $OutDir)
	$CompareOutput
	$StateCheckLines = @($CompareOutput | Where-Object { $_ -match '^RTS_NET_SMOKE STATE_CHECK ' })
	$PoolArguments = @($OutDir)
	if ($DrivePools) { $PoolArguments += '--drive' }
	$PoolOutput = @(& $Python.Source (Join-Path $PSScriptRoot 'compare_net_smoke_pools.py') @PoolArguments)
	$PoolOutput
	$StateCheckLines += @($PoolOutput | Where-Object { $_ -match '^RTS_NET_SMOKE STATE_CHECK ' })
	$CompareRuntimeActors = Join-Path $PSScriptRoot 'compare_net_smoke_runtime_actors.py'
	if ($DriveRuntimeActors -and (Test-Path $CompareRuntimeActors))
	{
		$RuntimeActorsOutput = @(& $Python.Source $CompareRuntimeActors $OutDir)
		$RuntimeActorsOutput
		$StateCheckLines += @($RuntimeActorsOutput | Where-Object { $_ -match '^RTS_NET_SMOKE STATE_CHECK ' })
	}
}
elseif (-not $Refusal)
{
	Write-Output "(no comparison: python or compare_net_smoke.py not found, or the host logged nothing)"
}

# M2 ev_core begin
if ($DriveEvents)
{
	$StateCheckNames += 'ev_core'
	if ($null -ne $Python)
	{
		$EventArgs = @($OutDir, '--rate', $EventsPerSecond)
		if ($HostPkt -match 'Loss=[1-9]') { $EventArgs += '--loss' }
		$EventOutput = @(& $Python.Source (Join-Path $PSScriptRoot 'compare_net_smoke_events.py') @EventArgs)
		$EventOutput
		$StateCheckLines += @($EventOutput | Where-Object { $_ -match '^RTS_NET_SMOKE STATE_CHECK ' })
	}
}
# M2 ev_core end
# M2 ev_fight begin
if ($DriveFight)
{
	$StateCheckNames += 'ev_fight'
	if ($null -ne $Python)
	{
		$FightArgs = @($OutDir, '--soldiers', $ScaleSoldiers, '--vehicles', $ScaleVehicles)
		if ($RenderFight) { $FightArgs += '--render-fight' }
		if ($HostPkt -match 'Loss=[1-9]') { $FightArgs += '--loss' }
		$FightOutput = @(& $Python.Source (Join-Path $PSScriptRoot 'compare_net_smoke_fight.py') @FightArgs)
		$FightOutput
		$StateCheckLines += @($FightOutput | Where-Object { $_ -match '^RTS_NET_SMOKE STATE_CHECK ' })
	}
}
# M2 ev_fight end
if ($Refusal) { $StateCheckNames = @() }
$StateCheckNames += @('m3_start','m3_error_counts')
if ($CoopCase) { $StateCheckNames += 'coop_match' }
if ($LiveCase) { $StateCheckNames += 'm3_live' }
if ($LiveCase -or $CoopCase) { $StateCheckNames += 'm3_cost' }
if ($null -ne $Python) {
	$ProfileName = if ($DriveFight) { 'fight' } elseif ($DriveVehicles -or $DriveSquads -or $DriveScale -or $DriveEvents -or $DriveRuntimeActors) { 'combined' } else { 'match' }
	$M3Args = @($OutDir, '--case', $M3Case, '--run', $RunId, '--fixture', $ProfileName)
	if ($CoopCase) { $M3Args += @('--coop', $CoopCase) }
	if ("$HostPkt,$ClientPkt" -match 'Loss=[1-9]') { $M3Args += '--loss' }
	$M3Output = @(& $Python.Source (Join-Path $PSScriptRoot 'compare_net_smoke_m3.py') @M3Args)
	$M3Output
	$StateCheckLines += @($M3Output | Where-Object { $_ -match '^RTS_NET_SMOKE STATE_CHECK ' })
}
$Reasons = @()
if ($null -eq $HostResult) { $Reasons += 'no_host_result_line' }
else
{
	if ($HostResult -notmatch 'RESULT PASS') { $Reasons += 'host_fail' }
	# A host without units has nothing the client could be compared with.
	if (-not $Refusal -and (Get-Field $HostResult 'units') -le 0) { $Reasons += 'host_saw_no_units' }
	if (-not $Refusal -and (Get-Field $HostResult 'shots') -eq 0)
	{
		Write-Output 'RTS_NET_SMOKE RUNNER WARNING host_fired_no_shots (the check gate2_no_weapon_fired_on_client proves nothing in this run)'
	}
}
if ($ProcessCase -and -not $DropConfirmed) { $Reasons += 'no_kill' }
if ($Takeover -and $DropConfirmed) {
	# The killed process has no exit summary. The live comparator requires the gate report before termination.
	if ($null -ne $ClientResult) { $Reasons += 'guest_exited_before_kill' }
}
elseif ($null -eq $ClientResult) { $Reasons += 'no_client_result_line' }
else
{
	if ($ClientResult -notmatch 'RESULT PASS') { $Reasons += 'client_fail' }
	# A vacuous check neither passed nor failed: the client had nothing to try that gate on.
	$VacuousChecks = [regex]::Match($ClientResult, ' vacuous=(\S+)').Groups[1].Value
	if ($VacuousChecks -ne '' -and $VacuousChecks -ne 'none')
	{
		Write-Output "RTS_NET_SMOKE RUNNER WARNING vacuous_checks=$VacuousChecks (these client checks prove nothing in this run)"
	}
	# One digest a second: fewer means the client stalled or its run was cut short.
	$ClientDigests = Get-Field $ClientResult 'digests'
	$ExpectedSeconds = $Seconds
	if ($Restarted) {
		$ClientDigests = @($ClientLines | Where-Object { $_ -match '^RTS_NET_SMOKE DIGEST ' }).Count
		# Only the kill-to-freeze interval advances simulation without a running guest.
		$PauseLine = $HostLines | Where-Object { $_ -match '^RTS_NET_SMOKE LIVE paused ' } | Select-Object -First 1
		if ($PauseLine -match 'utc=(\d+)') {
			$Gap = ([long]$Matches[1] - $KillTime) / [TimeSpan]::TicksPerSecond
			if ($Gap -ge 0 -and $Gap -le 5.5) { $ExpectedSeconds -= [math]::Floor($Gap) }
		}
	}
	if (-not $Refusal -and $ClientDigests -lt $ExpectedSeconds - 2) { $Reasons += "client_digests_${ClientDigests}_of_$ExpectedSeconds" }
}
if (-not $Refusal -and 'state_runtime_actors_arrive' -notin $StateCheckNames -and
    -not ($StateCheckLines -match '^RTS_NET_SMOKE STATE_CHECK (PASS state_runtime_actors_arrive |SKIP state_runtime_actors_arrive not judged \(no drive or host runtime actors\)$)')) {
    $Reasons += 'runtime_arrival_missing'
}
foreach ($StateCheckName in $StateCheckNames)
{
	$StateCheckLine = $StateCheckLines | Where-Object { $_ -match "^RTS_NET_SMOKE STATE_CHECK \w+ $StateCheckName( |$)" } |
		Select-Object -First 1
	# A check that was not judged (no python, no comparison) proves nothing: that is not a pass.
	if (-not $StateCheckLine) { $Reasons += "${StateCheckName}_not_judged" }
	elseif ($StateCheckLine -notmatch '^RTS_NET_SMOKE STATE_CHECK PASS ') { $Reasons += "${StateCheckName}_fail" }
}
if ("$HostExit" -ne '0') { $Reasons += "host_exit_$HostExit" }
if (-not ($Takeover -and $DropConfirmed) -and "$ClientExit" -ne '0') { $Reasons += "client_exit_$ClientExit" }
if ($Stopped.Count -gt 0) { $Reasons += "stopped_$($Stopped -join '_')" }
$Verdict = if ($Reasons.Count -eq 0) { 'PASS' } else { 'FAIL' }
$ReasonText = if ($Reasons.Count -eq 0) { 'none' } else { $Reasons -join ',' }
Write-Output ''
Write-Output "OUTPUT $OutDir"
Write-Output "RTS_NET_SMOKE RUNNER RESULT $Verdict reasons=$ReasonText run=$RunId port=$Port host_ready_seconds=$HostReadySecondsTaken total_seconds=$TotalSeconds host_exit=$HostExit client_exit=$ClientExit (PASS requires both successful exits, matching M3 evidence and every applicable drive check)"
if ($Verdict -eq 'PASS') { exit 0 } else { exit 1 }
