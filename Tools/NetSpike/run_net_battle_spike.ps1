# Phase 0 multiplayer spike (Docs/Multiplayer/HostModel_Design_Multiplayer.md section 13): a host runs a large
# two-player battle with stock actor replication, a second process joins as a spectator, both write CSV files.
#   .\run_net_battle_spike.ps1                                  # 50 vehicles + 50 squads + 20 buildings per player
#   .\run_net_battle_spike.ps1 -Vehicles 5 -Squads 5 -Buildings 4 -PhaseScale 0.4     # smoke run
#   .\run_net_battle_spike.ps1 -RateCap 0                       # keep Unreal's default 100 KB/s cap
# The host renders offscreen (fog of war needs a renderer, or player 1's units never see a target); the client runs
# without a renderer. Afterwards: python analyse_net_battle.py <output directory>.
param(
	[string]$Configuration = 'Development',
	[string]$OutputDirectory = '',
	[int]$Vehicles = 50,
	[int]$Squads = 50,
	[int]$Buildings = 20,
	[double]$PhaseScale = 1.0,
	[int]$SeparationCm = 10000,
	[int]$MarchCm = 3000,
	# Bytes per second the connection may use; 0 keeps the engine default (100000).
	[int]$RateCap = 4000000,
	[string]$Map = '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall',
	[string]$ExtraHostArguments = '',
	[string]$ExtraClientArguments = '',
	[int]$HostReadySeconds = 900,
	[int]$RunSeconds = 900
)

$Engine = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64'
$Exe = if ($Configuration -eq 'Development') { "$Engine\UnrealEditor-Cmd.exe" } else { "$Engine\UnrealEditor-Win64-DebugGame-Cmd.exe" }
$Project = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject'
if ($OutputDirectory -eq '') {
	$OutputDirectory = 'D:\UE5Projects\RTS_Survival\Saved\NetSpike\battle_' + (Get-Date -Format 'yyyyMMdd_HHmmss')
}
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
$HostLog = Join-Path $OutputDirectory 'host.log'
$ClientLog = Join-Path $OutputDirectory 'client.log'

$SharedArguments = @($Project, '/Engine/Maps/Entry?game=/Script/Engine.GameModeBase', '-game', '-unattended', '-nop4',
	'-nosound', '-nosplash', '-NoTimeouts', '-multihome=127.0.0.1', '-DisablePlugins=Fab,BpGeneratorUltimate',
	'-ExecCmds="Module Load RTS_NetSpike"', "-NetSpikeOut=$OutputDirectory", "-NetSpikeMap=$Map",
	"-NetSpikeVehicles=$Vehicles", "-NetSpikeSquads=$Squads", "-NetSpikeBuildings=$Buildings",
	"-NetSpikePhaseScale=$PhaseScale", "-NetSpikeSeparationCm=$SeparationCm", "-NetSpikeMarchCm=$MarchCm",
	"-NetSpikeRateCap=$RateCap")
if ($RateCap -gt 0) {
	$Driver = '[/Script/OnlineSubsystemUtils.IpNetDriver]'
	$Player = '[/Script/Engine.Player]'
	$SharedArguments += "-ini:Engine:${Driver}:MaxClientRate=$RateCap,${Driver}:MaxInternetClientRate=$RateCap,${Player}:ConfiguredInternetSpeed=$RateCap,${Player}:ConfiguredLanSpeed=$RateCap"
}
$HostArguments = $SharedArguments + @('-RenderOffscreen', '-windowed', '-ResX=640', '-ResY=360',
	'-NetSpikeRole=BattleHost', "-abslog=$HostLog")
if ($ExtraHostArguments -ne '') { $HostArguments += $ExtraHostArguments }
$ClientArguments = $SharedArguments + @('-nullrhi', '-NetSpikeRole=BattleClient', "-abslog=$ClientLog")
if ($ExtraClientArguments -ne '') { $ClientArguments += $ExtraClientArguments.Split(' ') }

function Get-SpikeLines([string]$Log) {
	if (-not (Test-Path $Log)) { return @() }
	return @(Select-String -Path $Log -CaseSensitive -Pattern 'RTS_NETBATTLE' | ForEach-Object { $_.Line.Substring($_.Line.IndexOf('RTS_NETBATTLE')) })
}

Write-Output "== host -> $HostLog"
$HostProcess = Start-Process -FilePath $Exe -PassThru -WindowStyle Hidden -ArgumentList $HostArguments

$Port = 0
$Deadline = (Get-Date).AddSeconds($HostReadySeconds)
while ((Get-Date) -lt $Deadline -and -not $HostProcess.HasExited -and $Port -eq 0) {
	Start-Sleep -Seconds 2
	$Listening = Get-SpikeLines $HostLog | Where-Object { $_ -match 'listening port=(\d+)' } | Select-Object -First 1
	if ($Listening -and $Listening -match 'listening port=(\d+)') { $Port = [int]$Matches[1] }
}

$ClientProcess = $null
if ($Port -ne 0) {
	Write-Output "== client -> $ClientLog (host port $Port)"
	$ClientProcess = Start-Process -FilePath $Exe -PassThru -WindowStyle Hidden `
		-ArgumentList ($ClientArguments + @("-NetSpikeAddress=127.0.0.1:$Port"))
	$Deadline = (Get-Date).AddSeconds($RunSeconds)
	while ((Get-Date) -lt $Deadline -and -not ($HostProcess.HasExited -and $ClientProcess.HasExited)) {
		Start-Sleep -Seconds 2
	}
}

# A process still alive here hangs: it would keep the editor DLL locked for every other build.
foreach ($Process in @($HostProcess, $ClientProcess)) {
	if ($null -ne $Process -and -not $Process.HasExited) {
		Write-Output "Stopping hung process $($Process.Id)"
		Stop-Process -Id $Process.Id -Force
	}
}

Write-Output ''
Write-Output '-- host'
Get-SpikeLines $HostLog | ForEach-Object { Write-Output $_ }
Write-Output '-- client'
Get-SpikeLines $ClientLog | ForEach-Object { Write-Output $_ }
Write-Output ''
Write-Output "OUTPUT $OutputDirectory"
$Result = Get-SpikeLines $HostLog | Where-Object { $_ -match 'RTS_NETBATTLE host RESULT' } | Select-Object -Last 1
if ($null -eq $Result) {
	Write-Output "RTS_NETBATTLE host RESULT FAIL reasons=no_result_line host_exit=$($HostProcess.ExitCode) port=$Port"
	exit 1
}
if ($Result -match 'RESULT PASS') { exit 0 } else { exit 1 }
