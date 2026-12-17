# Records how single-player maps run (performance and behaviour) so multiplayer work can be compared with it.
#
# Each scenario plays a map unattended in the Development editor's game mode, rendered offscreen, with the
# single-player baseline recorder on (-RTSSpBaseline). Scenarios run one after another, never side by side.
#
# usage: powershell -File run_sp_baseline.ps1 -Label before_phase1 [-Runs 3] [-Scenarios berlin_soak,berlin_chain,marder_chain]
#        [-Minutes 12] [-Root D:\UE5Projects\RTS_Survival\Saved\SinglePlayerBaseline]
# Output: <Root>\<Label>\<scenario>\run<N>\ (game.log, sp_baseline_windows.csv, sp_baseline_profile.csv, meta.json)
# Compare two labels with: python compare_sp_baseline.py <Root>\<baseline label> <Root>\<candidate label>
param(
	[Parameter(Mandatory = $true)][string]$Label,
	[int]$Runs = 3,
	[string]$Scenarios = 'berlin_soak,berlin_chain,marder_chain',
	[int]$Minutes = 12,
	[string]$Root = 'D:\UE5Projects\RTS_Survival\Saved\SinglePlayerBaseline',
	[string]$Project = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject',
	# Wait for a PC without other Unreal processes before every run, and record a run again when one started during it.
	[switch]$RequireQuiet,
	[double]$MaxWaitHours = 20,
	# Extra game switches for every run, comma separated, written without the leading dash (for example HostVisibilityGridCompare).
	[string]$ExtraFlags = '',
	[string]$Editor = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
)
$ErrorActionPreference = 'Stop'
$Berlin = '/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin'
$Marder = '/Game/RTS_Survival/Maps/GerMissions/Ger_MarderStugMission'
$Seconds = $Minutes * 60
# Map, driver switches, and the log line that says the driver is done.
# Every run holds the camera on one spot per map: units in view cost about 15% frame time, and without this the
# camera starts on a different spot from run to run.
$BerlinCamera = @('-RTSSpBaselineCameraX=50000', '-RTSSpBaselineCameraY=6600')
$MarderCamera = @('-RTSSpBaselineCameraX=12026', '-RTSSpBaselineCameraY=-24500')
$Catalogue = @{
	# The soak bot plays the human side: harvesters, buildings, expansions, training, attack waves.
	berlin_soak  = @{ Map = $Berlin; Done = 'RTS_SOAK RESULT'
		Args = @('-RTSSoak', '-RTSSoakSeed=1337', "-RTSSoakMinutes=$Minutes", '-RTSMemLogFullGCSeconds=100000') }
	# The mission chain audit walks every mission of the map and checks owners, enemy formations and damage.
	berlin_chain = @{ Map = $Berlin; Done = 'RTS_MAP_SMOKE_TEST RESULT'
		Args = @('-RTSMapSmokeTest', "-RTSMapSmokeTestSeconds=$Seconds", '-RTSMissionChainAudit') }
	marder_chain = @{ Map = $Marder; Done = 'RTS_MAP_SMOKE_TEST RESULT'
		Args = @('-RTSMapSmokeTest', "-RTSMapSmokeTestSeconds=$Seconds", '-RTSMissionChainAudit') }
	# The player does nothing: the mission script and the enemy AI run alone. The most repeatable timing.
	berlin_idle  = @{ Map = $Berlin; Done = 'RTS_MAP_SMOKE_TEST RESULT'
		Args = @('-RTSMapSmokeTest', "-RTSMapSmokeTestSeconds=$Seconds") }
	marder_idle  = @{ Map = $Marder; Done = 'RTS_MAP_SMOKE_TEST RESULT'
		Args = @('-RTSMapSmokeTest', "-RTSMapSmokeTestSeconds=$Seconds") }
}
$UserDir = Join-Path $Root 'userdir'
$Engine = '[/Script/Engine.Engine]'

function Get-GitState([string]$Directory) {
	$Head = (& git -C $Directory rev-parse --short HEAD) 2>$null
	$Dirty = @(& git -C $Directory status --porcelain 2>$null).Count
	return @{ head = "$Head"; dirty_files = $Dirty }
}

function Get-OtherUnreal([int]$OwnId) {
	return @(Get-Process | Where-Object { ($_.ProcessName -like 'Unreal*' -or $_.ProcessName -like 'RTS_Survival*') -and $_.Id -ne $OwnId } |
		ForEach-Object { $_.ProcessName } | Sort-Object -Unique)
}

$QuietDeadline = (Get-Date).AddHours($MaxWaitHours)
function Wait-Quiet() {
	# Three empty checks 30 seconds apart, so a gap between two runs of another session's script does not count.
	$Checks = 0
	while ($Checks -lt 3) {
		if ((Get-Date) -gt $QuietDeadline) { Write-Output "GAVE_UP still busy after $MaxWaitHours hours"; exit 2 }
		if ((Get-OtherUnreal 0).Count -eq 0) { $Checks++ } else { $Checks = 0 }
		Start-Sleep -Seconds 30
	}
}

function Invoke-Scenario([string]$Name, [int]$Run) {
	$Scenario = $Catalogue[$Name]
	$Dir = Join-Path $Root "$Label\$Name\run$Run"
	if (Test-Path $Dir) { Remove-Item -Recurse -Force $Dir }
	New-Item -ItemType Directory -Force $Dir | Out-Null
	$Log = Join-Path $Dir 'game.log'
	$Arguments = @($Project, $Scenario.Map, '-game', '-RenderOffscreen', '-windowed', '-ResX=1280', '-ResY=720',
		'-unattended', '-nosound', '-nosplash', '-NoVSync', "-UserDir=$UserDir", "-abslog=$Log",
		'-RTSSpBaseline', "-RTSSpBaselineDir=$Dir", '-RTSSpBaselineCsvProfile', "-RTSMissionChainAuditDir=$Dir",
		'-DPCVars=t.MaxFPS=0,r.VSync=0',
		"-ini:Engine:${Engine}:bUseFixedFrameRate=False,${Engine}:bSmoothFrameRate=False") + $Scenario.Args + $(if ($Scenario.Map -eq $Berlin) { $BerlinCamera } else { $MarderCamera })
	if ($ExtraFlags) { $Arguments += $ExtraFlags.Split(',') | ForEach-Object { '-' + $_.Trim().TrimStart('-') } }
	$Meta = @{
		label = $Label; scenario = $Name; run = $Run; started = (Get-Date).ToString('s'); minutes = $Minutes
		main_repo = Get-GitState 'D:\UE5Projects\RTS_Survival'
		source_repo = Get-GitState 'D:\UE5Projects\RTS_Survival\Source'
		gpu_used_mib_before = "$(& nvidia-smi --query-gpu=memory.used --format=csv,noheader,nounits)"
		other_unreal_processes = @(Get-Process | Where-Object { $_.ProcessName -like 'Unreal*' -or $_.ProcessName -like 'RTS_Survival*' } |
			ForEach-Object { $_.ProcessName })
		arguments = ($Arguments -join ' ')
	}
	$Meta | ConvertTo-Json -Depth 4 | Out-File -Encoding utf8 (Join-Path $Dir 'meta.json')
	$Process = Start-Process -FilePath $Editor -ArgumentList $Arguments -PassThru -WindowStyle Hidden
	$Deadline = (Get-Date).AddSeconds($Seconds + 1500)
	$DoneAt = $null
	$Disturbers = @{}
	while (-not $Process.HasExited) {
		Start-Sleep -Seconds 10
		foreach ($Other in (Get-OtherUnreal $Process.Id)) { $Disturbers[$Other] = $true }
		if ($null -eq $DoneAt -and (Test-Path $Log) -and (Select-String -Path $Log -SimpleMatch $Scenario.Done -Quiet)) {
			$DoneAt = Get-Date
		}
		$IsLate = (Get-Date) -gt $Deadline
		$IsDoneButHanging = $null -ne $DoneAt -and ((Get-Date) - $DoneAt).TotalSeconds -gt 90
		if ($IsLate -or $IsDoneButHanging) {
			# Only the process this script started.
			Stop-Process -Id $Process.Id -Force
			break
		}
	}
	$Meta.disturbed_by = @($Disturbers.Keys)
	$Meta.ended = (Get-Date).ToString('s')
	$Meta | ConvertTo-Json -Depth 4 | Out-File -Encoding utf8 (Join-Path $Dir 'meta.json')
	$script:LastRunDisturbed = $Disturbers.Count -gt 0
	$HasResult = (Test-Path $Log) -and (Select-String -Path $Log -SimpleMatch 'RTS_SPB RESULT' -Quiet)
	return $HasResult
}

foreach ($Name in $Scenarios.Split(',')) {
	if (-not $Catalogue.ContainsKey($Name)) { throw "Unknown scenario $Name" }
	for ($Run = 1; $Run -le $Runs; $Run++) {
		if ($RequireQuiet) { Wait-Quiet }
		$Ok = Invoke-Scenario $Name $Run
		$Redo = 0
		while ($RequireQuiet -and $script:LastRunDisturbed -and $Redo -lt 4) {
			$Redo++
			Write-Output "REDO $Name run$Run (another Unreal process ran beside it), attempt $Redo"
			Wait-Quiet
			$Ok = Invoke-Scenario $Name $Run
		}
		if ($RequireQuiet -and $script:LastRunDisturbed) { Write-Output "DISTURBED $Name run$Run kept after $Redo redos" }
		if (-not $Ok) {
			# The command-line editor crashes at start about every second time (garbage collector start-up); once more.
			Write-Output "RETRY $Name run$Run (no RTS_SPB RESULT line)"
			if ($RequireQuiet) { Wait-Quiet }
			$Ok = Invoke-Scenario $Name $Run
		}
		$Log = Join-Path $Root "$Label\$Name\run$Run\game.log"
		Write-Output "== $Name run$Run ok=$Ok"
		if (Test-Path $Log) {
			Select-String -Path $Log -Pattern 'RTS_SPB RESULT|RTS_SOAK RESULT|RTS_MAP_SMOKE_TEST RESULT|RTS_MCA RESULT' |
				ForEach-Object { $Line = $_.Line; Write-Output ('   ' + $Line.Substring($Line.IndexOf('RTS_')).Substring(0, [Math]::Min(230, $Line.Length - $Line.IndexOf('RTS_')))) }
		}
	}
}
Write-Output "OUTPUT $(Join-Path $Root $Label)"
