# Host-only path adherence measurement (Docs/Multiplayer/PathAdherence_Measurement_Multiplayer.md): starts ONE
# headless single-player process on a map with -PathAdherenceMeasure. URTSPathAdherenceSubsystem samples every moving
# ground unit ten times a game second, logs RTS_PATH_ADHERENCE lines every 10 game seconds and at the end, and quits
# by itself after -Seconds game seconds of measuring.
# Output in Saved/Multiplayer/<Label>/: path_adherence.log (the whole log), results.txt (the RTS_PATH_ADHERENCE
# lines without the trace, timestamp and category cut), trace.txt (the TRACE and TRACE_PATH lines, with -Trace or
# -Solo) and motion.csv (with -DumpCsv).
# Usage: powershell -File run_path_adherence.ps1 -Label adherence1 [-Map /Game/...] [-Seconds 120] [-Drive] [-Solo]
#        [-Trace N] [-TraceKind kind] [-DumpCsv] [-NoStartGame] [-ExtraFlags Flag1,Name=Value]
# From Git Bash the -Map argument needs MSYS_NO_PATHCONV=1 in front of the command, or Git Bash rewrites /Game/...
# into a Windows path under its own install folder and the engine loads no map:
#   MSYS_NO_PATHCONV=1 powershell -File run_path_adherence.ps1 -Label solo1 -Solo -Map /Game/RTS_Survival/Maps/...
# From PowerShell or cmd nothing is needed.
#   -Drive        the measurement spawns a few tanks, an armoured car, a harvester, two squads, an anti-tank gun and
#                 two hostile units and orders player 1's units around a figure of eight (-PathAdherenceDriveUnits).
#                 Without it the measurement only watches what moves on the map by itself.
#   -Solo         the validation run (-PathAdherenceDriveSolo): one tank, one armoured car and one squad, each
#                 alone on a straight lane with no hostile unit, sent from end to end with a plain move order every
#                 20 game seconds. Implies -Trace 3 -TraceKind all unless they are given. Wins over -Drive.
#   -Trace N      every sample of the first N units of each traced kind that start moving is logged
#                 (-PathAdherenceTrace=N) and collected in trace.txt.
#   -TraceKind    the kind that is traced: tracked_vehicle, wheeled_truck_harvester, infantry_soldier, squad_centre,
#                 team_weapon_crew, team_weapon_gun or all. Without it the two vehicle kinds are traced.
#   -DumpCsv      one row per moving unit per sample goes to motion.csv (-PathAdherenceDumpCsv), 200,000 rows at
#                 most: the motion a keyframe send rule can be replayed on.
#   -NoStartGame  the start button is not pressed for the run (-PathAdherenceStartGame is left out); only useful
#                 with extra flags that start the match themselves.
# Extra flags are one text: names separated by commas, no spaces, each without its leading dash. A flag with a value
# is written Name=Value.
# Only the process this script started, and what that process started, is ever stopped.
# PASS (exit code 0) means: the process reached "RTS_PATH_ADHERENCE RESULT PASS" (units moved and were measured) and
# ended with exit code 0. It says nothing about whether path plus progress pays: that is what the numbers say.
param(
	[Parameter(Mandatory = $true)][string]$Label,
	[string]$Map = '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall',
	# Game seconds that are measured.
	[int]$Seconds = 120,
	[switch]$Drive,
	[switch]$Solo,
	# Units of each traced kind whose every sample is logged; 0 = no trace (3 with -Solo).
	[int]$Trace = 0,
	[string]$TraceKind = '',
	[switch]$DumpCsv,
	[switch]$NoStartGame,
	# Real seconds the map may take to load and the match to start.
	[int]$StartTimeoutSeconds = 300,
	[string]$ExtraFlags = '',
	[string]$Editor = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
)

$Project = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject'
$OutDir = "D:\UE5Projects\RTS_Survival\Saved\Multiplayer\$Label"
$Log = Join-Path $OutDir 'path_adherence.log'
$ResultsFile = Join-Path $OutDir 'results.txt'
$TraceFile = Join-Path $OutDir 'trace.txt'
$CsvFile = Join-Path $OutDir 'motion.csv'
$Marker = 'RTS_PATH_ADHERENCE '
$TracePattern = '^RTS_PATH_ADHERENCE TRACE(_PATH)? '
# The solo run is only useful with the trace of its units: the two vehicles, three soldiers and the squad's centre.
$SoloTraceUnits = 3
if ($Solo -and $Trace -le 0) { $Trace = $SoloTraceUnits }
if ($Solo -and $TraceKind -eq '') { $TraceKind = 'all' }
# The engine needs this long to boot before the measurement's own start timeout begins to count.
$EngineBootSeconds = 120
# A headless process can run slower than real time: the measured game seconds may take this many times longer.
$SlowRunFactor = 3

New-Item -ItemType Directory -Force $OutDir | Out-Null
# A file of an earlier run with the same label must not be read as this run's. One that cannot be deleted is
# still held by a process of that run.
foreach ($Old in @('path_adherence.log', 'results.txt', 'trace.txt', 'motion.csv'))
{
	$OldPath = Join-Path $OutDir $Old
	if (-not (Test-Path $OldPath)) { continue }
	Remove-Item $OldPath -Force -ErrorAction SilentlyContinue
	if (Test-Path $OldPath)
	{
		Write-Output "RTS_PATH_ADHERENCE RUNNER RESULT FAIL reasons=old_file_in_use file=$OldPath (a process of an earlier run with this label still holds it; end it or use another -Label)"
		exit 2
	}
}

function Get-AdherenceLines([string]$LogPath)
{
	if (-not (Test-Path $LogPath)) { return @() }
	# Case sensitive: the log category spells it LogRTSPathAdherence. The timestamp and the category are cut.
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
	'-ResY=360', '-PathAdherenceMeasure', "-PathAdherenceSeconds=$Seconds",
	"-PathAdherenceStartTimeout=$StartTimeoutSeconds", "-abslog=`"$Log`"")
if (-not $NoStartGame) { $Arguments += '-PathAdherenceStartGame' }
if ($Solo) { $Arguments += '-PathAdherenceDriveSolo' }
elseif ($Drive) { $Arguments += '-PathAdherenceDriveUnits' }
if ($Trace -gt 0) { $Arguments += "-PathAdherenceTrace=$Trace" }
if ($TraceKind -ne '') { $Arguments += "-PathAdherenceTraceKind=$TraceKind" }
if ($DumpCsv) { $Arguments += "-PathAdherenceDumpCsv=`"$CsvFile`"" }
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

$AllLines = @(Get-AdherenceLines $Log)
$TraceLines = @($AllLines | Where-Object { $_ -match $TracePattern })
$Lines = @($AllLines | Where-Object { $_ -notmatch $TracePattern })
$Lines | Set-Content -Encoding utf8 $ResultsFile
if ($TraceLines.Count -gt 0) { $TraceLines | Set-Content -Encoding utf8 $TraceFile }

$ResultLine = $Lines | Where-Object { $_ -match '^RTS_PATH_ADHERENCE RESULT ' } | Select-Object -Last 1
$ExitCode = if ($null -ne $Process) { $Process.ExitCode } else { 'not_started' }
$TotalSeconds = [int]((Get-Date) - $Started).TotalSeconds

Write-Output ''
Write-Output "-- $($Lines.Count) RTS_PATH_ADHERENCE lines and $($TraceLines.Count) trace lines, exit=$ExitCode; the lines of the end of the run:"
$Lines | Where-Object { $_ -match ' final=1 ' -or $_ -match '^RTS_PATH_ADHERENCE (RESULT|DRIVER|NOTE) ' } |
	ForEach-Object { "    $_" }

$Reasons = @()
if ($null -eq $ResultLine) { $Reasons += 'no_result_line' }
elseif ($ResultLine -match '^RTS_PATH_ADHERENCE RESULT NO_MOVEMENT') { $Reasons += 'nothing_moved' }
elseif ($ResultLine -notmatch '^RTS_PATH_ADHERENCE RESULT PASS') { $Reasons += 'measurement_fail' }
if (($Drive -or $Solo) -and ($Lines | Where-Object { $_ -match '^RTS_PATH_ADHERENCE DRIVER FAIL' })) { $Reasons += 'driver_fail' }
if ($Trace -gt 0 -and $TraceLines.Count -eq 0) { $Reasons += 'no_trace_lines' }
if ($DumpCsv -and -not (Test-Path $CsvFile)) { $Reasons += 'no_motion_csv' }
if ("$ExitCode" -ne '0') { $Reasons += "exit_$ExitCode" }
if ($WasStopped) { $Reasons += 'stopped_by_runner' }
$Verdict = if ($Reasons.Count -eq 0) { 'PASS' } else { 'FAIL' }
$ReasonText = if ($Reasons.Count -eq 0) { 'none' } else { $Reasons -join ',' }
Write-Output ''
Write-Output "OUTPUT $OutDir"
Write-Output "RTS_PATH_ADHERENCE RUNNER RESULT $Verdict reasons=$ReasonText label=$Label seconds=$Seconds drive=$([int][bool]$Drive) solo=$([int][bool]$Solo) trace=$Trace csv=$([int][bool]$DumpCsv) total_seconds=$TotalSeconds exit=$ExitCode (PASS = the measurement reached RESULT PASS with exit code 0; read the kind lines in results.txt for what it measured)"
if ($Verdict -eq 'PASS') { exit 0 } else { exit 1 }
