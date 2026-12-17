# Host-only weapon fire and infantry formation measurement
# (Docs/Multiplayer/FireRates_FormationOffsets_Measurement_Multiplayer.md): starts ONE headless single-player process
# on a map with -FireMeasure. URTSFireMeasureSubsystem counts shots, shells, firing states, target changes, damage
# and deaths per kind of weapon and compares every soldier with a place in its squad's formation, logs
# RTS_FIRE_MEASURE lines every 10 game seconds and at the end, and quits by itself after -Seconds game seconds of
# measuring.
# Output in Saved/Multiplayer/<Label>/: fire_measure.log (the whole log) and results.txt (the RTS_FIRE_MEASURE lines
# with the timestamp and category cut).
# Usage: powershell -File run_fire_measure.ps1 -Label fire1 [-Map /Game/...] [-Seconds 180] [-Drive] [-NoStartGame]
#        [-ExtraFlags Flag1,Name=Value]
# From Git Bash the -Map argument needs MSYS_NO_PATHCONV=1 in front of the command, or Git Bash rewrites /Game/...
# into a Windows path under its own install folder and the engine loads no map:
#   MSYS_NO_PATHCONV=1 powershell -File run_fire_measure.ps1 -Label fire1 -Drive -Map /Game/RTS_Survival/Maps/...
# From PowerShell or cmd nothing is needed.
#   -Drive        the measurement makes a fight (-FireMeasureDrive): tanks, an anti-tank gun, a machine gun squad,
#                 rifle squads and a mortar of player 1 against tanks and infantry of player 2 that are spawned
#                 again when they die, attack-move orders to and fro and one attack-ground order of a tank every
#                 30 game seconds. Without it the measurement only watches what fights on the map by itself.
#   -NoStartGame  the start button is not pressed for the run (-FireMeasureStartGame is left out); only useful
#                 with extra flags that start the match themselves.
# Extra flags are one text: names separated by commas, no spaces, each without its leading dash. A flag with a value
# is written Name=Value.
# Only the process this script started, and what that process started, is ever stopped.
# PASS (exit code 0) means: the process reached "RTS_FIRE_MEASURE RESULT PASS" (a weapon fired while it measured)
# and ended with exit code 0. It says nothing about which design is cheaper: that is what the numbers say.
param(
	[Parameter(Mandatory = $true)][string]$Label,
	[string]$Map = '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall',
	# Game seconds that are measured.
	[int]$Seconds = 180,
	[switch]$Drive,
	[switch]$NoStartGame,
	# Real seconds the map may take to load and the match to start.
	[int]$StartTimeoutSeconds = 300,
	[string]$ExtraFlags = '',
	[string]$Editor = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
)

$Project = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject'
$OutDir = "D:\UE5Projects\RTS_Survival\Saved\Multiplayer\$Label"
$Log = Join-Path $OutDir 'fire_measure.log'
$ResultsFile = Join-Path $OutDir 'results.txt'
$Marker = 'RTS_FIRE_MEASURE '
# The engine needs this long to boot before the measurement's own start timeout begins to count.
$EngineBootSeconds = 120
# A headless process can run slower than real time: the measured game seconds may take this many times longer.
$SlowRunFactor = 3

New-Item -ItemType Directory -Force $OutDir | Out-Null
# A file of an earlier run with the same label must not be read as this run's. One that cannot be deleted is
# still held by a process of that run.
foreach ($Old in @('fire_measure.log', 'results.txt'))
{
	$OldPath = Join-Path $OutDir $Old
	if (-not (Test-Path $OldPath)) { continue }
	Remove-Item $OldPath -Force -ErrorAction SilentlyContinue
	if (Test-Path $OldPath)
	{
		Write-Output "RTS_FIRE_MEASURE RUNNER RESULT FAIL reasons=old_file_in_use file=$OldPath (a process of an earlier run with this label still holds it; end it or use another -Label)"
		exit 2
	}
}

function Get-FireMeasureLines([string]$LogPath)
{
	if (-not (Test-Path $LogPath)) { return @() }
	# Case sensitive: the log categories spell it LogRTSFireMeasure. The timestamp and the category are cut.
	return @(Select-String -Path $LogPath -CaseSensitive -SimpleMatch $Marker |
		ForEach-Object { $_.Line.Substring($_.Line.IndexOf($Marker)) })
}

function Stop-MeasureProcessTree($Process)
{
	# Only the process this script started, with whatever that process started itself.
	if ($null -eq $Process -or $Process.HasExited) { return $false }
	Write-Host "Stopping process $($Process.Id) and its child processes"
	& taskkill.exe /PID $Process.Id /T /F | Out-Null
	$Process.WaitForExit(10000) | Out-Null
	return $true
}

function Get-ExtraFlags([string]$Text)
{
	return @($Text -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_ -ne '' } | ForEach-Object { "-$_" })
}

# Rendered offscreen: the fog of war needs a renderer, or player 1's units never see a target and nothing fights.
$Arguments = @("`"$Project`"", $Map, '-game', '-unattended', '-nosound', '-nosplash', '-nop4', '-NoTimeouts',
	'-DisablePlugins=Fab,BpGeneratorUltimate', '-NoLiveCoding', '-RenderOffscreen', '-windowed', '-ResX=640',
	'-ResY=360', '-FireMeasure', "-FireMeasureSeconds=$Seconds", "-FireMeasureStartTimeout=$StartTimeoutSeconds",
	"-abslog=`"$Log`"")
if (-not $NoStartGame) { $Arguments += '-FireMeasureStartGame' }
if ($Drive) { $Arguments += '-FireMeasureDrive' }
$Arguments += Get-ExtraFlags $ExtraFlags

$Started = Get-Date
$Process = $null
$WasStopped = $false
try
{
	Write-Output "== measuring $Seconds game seconds on $Map -> $Log"
	$Process = Start-Process -FilePath $Editor -ArgumentList $Arguments -PassThru -WindowStyle Hidden
	# Reading the handle now keeps the exit code readable after the process has ended.
	$null = $Process.Handle

	# The process ends itself after its RESULT line; the deadline only catches one that hangs.
	$Deadline = (Get-Date).AddSeconds($EngineBootSeconds + $StartTimeoutSeconds + $Seconds * $SlowRunFactor + 60)
	while ((Get-Date) -lt $Deadline -and -not $Process.HasExited)
	{
		Start-Sleep -Seconds 2
	}
}
finally
{
	# Also reached when the script is interrupted or fails: a process left alive would keep the editor DLL locked
	# for the next build and hold this label's log file.
	$WasStopped = Stop-MeasureProcessTree $Process
}

$Lines = @(Get-FireMeasureLines $Log)
$Lines | Set-Content -Encoding utf8 $ResultsFile

$ResultLine = $Lines | Where-Object { $_ -match '^RTS_FIRE_MEASURE RESULT ' } | Select-Object -Last 1
$ExitCode = if ($null -ne $Process) { $Process.ExitCode } else { 'not_started' }
$TotalSeconds = [int]((Get-Date) - $Started).TotalSeconds

Write-Output ''
Write-Output "-- $($Lines.Count) RTS_FIRE_MEASURE lines, exit=$ExitCode; the lines of the end of the run:"
$Lines | Where-Object { $_ -match ' final=1 ' -or $_ -match '^RTS_FIRE_MEASURE (RESULT|NOTE) ' -or $_ -match '^RTS_FIRE_MEASURE DRIVER (started|FAIL|skipped|order_refused) ' } |
	ForEach-Object { "    $_" }

$Reasons = @()
if ($null -eq $ResultLine) { $Reasons += 'no_result_line' }
elseif ($ResultLine -match '^RTS_FIRE_MEASURE RESULT NO_FIRE') { $Reasons += 'nothing_fired' }
elseif ($ResultLine -notmatch '^RTS_FIRE_MEASURE RESULT PASS') { $Reasons += 'measurement_fail' }
if ($Drive -and ($Lines | Where-Object { $_ -match '^RTS_FIRE_MEASURE DRIVER FAIL' })) { $Reasons += 'driver_fail' }
if ("$ExitCode" -ne '0') { $Reasons += "exit_$ExitCode" }
if ($WasStopped) { $Reasons += 'stopped_by_runner' }
$Verdict = if ($Reasons.Count -eq 0) { 'PASS' } else { 'FAIL' }
$ReasonText = if ($Reasons.Count -eq 0) { 'none' } else { $Reasons -join ',' }
Write-Output ''
Write-Output "OUTPUT $OutDir"
Write-Output "RTS_FIRE_MEASURE RUNNER RESULT $Verdict reasons=$ReasonText label=$Label seconds=$Seconds drive=$([int][bool]$Drive) total_seconds=$TotalSeconds exit=$ExitCode (PASS = the measurement reached RESULT PASS with exit code 0; read the kind, BYTES and FORMATION lines in results.txt for what it measured)"
if ($Verdict -eq 'PASS') { exit 0 } else { exit 1 }
