<#
Crash suite: runs every scenario of Source/RTS_Survival/UnitTests/CrashSuite headless, in several game processes side
by side, on simulated time. A crash or a hang costs one scenario: the group starts again after it.
  run_crash_suite.ps1                        everything, two kill variants per phase
  run_crash_suite.ps1 -Filter Enemy.Wave     only the scenarios whose name contains the text
  run_crash_suite.ps1 -Full                  all four kill variants per phase
  run_crash_suite.ps1 -SelfTest              proves that a planted stale pointer is caught
Exit code 0 only when every scenario passed. Report: Saved/CrashSuite/<time>/report.txt. More: Source/Docs/Testing/CrashSuite.md
#>
[CmdletBinding()]
param(
    [string]$Filter = '',
    # Any of Field, Enemy, Skirmish, Coop.
    [string[]]$Group = @('Field','Enemy','Skirmish','Coop'),
    [ValidateSet('DebugGame','Development')][string]$Config = 'DebugGame',
    [switch]$Full,
    [switch]$SelfTest,
    # Processes at once; each needs about 7 GB. By default as many as fit in the free memory, at most 5.
    [ValidateRange(0,8)][int]$Parallel = 0,
    # A group with more scenarios than this is split over processes; each costs a map load of 25 seconds.
    [ValidateRange(5,500)][int]$ScenariosPerProcess = 22,
    # No new result line for this long means that the game hangs.
    [ValidateRange(20,600)][int]$HangSeconds = 120,
    # Loading the map from a cold or busy disk takes minutes, from a warm one 20 seconds.
    [ValidateRange(60,1200)][int]$StartSeconds = 420,
    [ValidateRange(0,200)][int]$MaxCrashes = 25
)
$ErrorActionPreference = 'Stop'
# With 'powershell -File' a list arrives as one text.
$Group = @($Group -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_ })
$Unknown = @($Group | Where-Object { $_ -notin 'Field','Enemy','Skirmish','Coop' })
if ($Unknown) { Write-Output "unknown group: $Unknown"; exit 2 }
$Root = (Resolve-Path "$PSScriptRoot\..\..\..").Path
$EngineBinaries = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64'
$Exe = if ($Config -eq 'DebugGame') { "$EngineBinaries\UnrealEditor-Win64-DebugGame-Cmd.exe" } else { "$EngineBinaries\UnrealEditor-Cmd.exe" }
if ($SelfTest) { $Filter = 'SelfTest'; $Group = @('Enemy') }
# Read from the sources: a map is not loaded when none of its scenarios is wanted, and a large group is split.
$Sources = Get-ChildItem "$Root\Source\RTS_Survival\UnitTests\CrashSuite\Scenarios\*.cpp" | Get-Content -Raw
$Counts = @{}
[regex]::Matches($Sources -join "`n", 'RTS_CRASH_SCENARIO\(\s*\w+\s*,\s*"([^"]+)"\s*,\s*EGroup::(\w+)') |
    Where-Object { $_.Groups[1].Value -like "*$Filter*" -or $Filter.StartsWith($_.Groups[1].Value) } |
    ForEach-Object { $Counts[$_.Groups[2].Value]++ }
$Group = @($Group | Where-Object { $Counts[$_] })
if (-not $Group) { Write-Output "no scenario matches '$Filter'"; exit 2 }
$UnitTestMaps = '/Game/RTS_Survival/Maps/UnitTests'
$Maps = @{ Field = "$UnitTestMaps/RTS_ToCopySmall"; Enemy = "$UnitTestMaps/UT_EnemyAI"; Skirmish = "$UnitTestMaps/RTS_ToCopySmall"; Coop = "$UnitTestMaps/RTS_ToCopySmall" }
# Without shared state between the processes two of them could not write their settings and logs at once.
$Run = "$Root\Saved\CrashSuite\$(Get-Date -Format yyyyMMdd-HHmmss)"
New-Item -ItemType Directory -Force $Run | Out-Null
if ($Parallel -eq 0) {
    $FreeGB = (Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory / 1MB
    $Parallel = [Math]::Max(1, [Math]::Min(5, [Math]::Floor(($FreeGB - 4) / 7)))
}
$Started = Get-Date

function Start-Group($State) {
    $State.Launch++
    $State.Log = "$Run\$($State.Name)_$($State.Launch).log"
    $SuiteSwitch = if ($Filter) { "-RTSCrashSuite=$Filter" } else { '-RTSCrashSuite' }
    $Arguments = @("$Root\RTS_Survival.uproject", $Maps[$State.Group], '-game', '-nullrhi', '-nosound', '-unattended', '-nop4', '-nosplash',
        '-NoLiveCoding', '-DisablePlugins=Fab,BpGeneratorUltimate', '-benchmark', '-fps=30', $SuiteSwitch, "-RTSCrashGroup=$($State.Group)", "-RTSCrashShard=$($State.Shard)", "-RTSCrashShardCount=$($State.ShardCount)",
        "-RTSCrashResults=$($State.Results)", "-abslog=$($State.Log)")
    if ($Full) { $Arguments += '-RTSCrashFull' }
    $State.Process = Start-Process $Exe -ArgumentList $Arguments -PassThru -WindowStyle Hidden
    # Without reading the handle now, the exit code of a finished process is lost.
    $null = $State.Process.Handle
    $State.LastChange = Get-Date
    $State.LastSize = if (Test-Path $State.Results) { (Get-Item $State.Results).Length } else { 0 }
    $State.Loading = $true
}
function Read-Lines($State) { if (Test-Path $State.Results) { @(Get-Content $State.Results -Encoding UTF8) } else { @() } }
function Get-Unfinished($Lines) {
    $Begun = @($Lines | Where-Object { $_ -like "BEGIN`t*" } | ForEach-Object { $_.Split("`t")[1] })
    $Closed = @($Lines | Where-Object { $_ -match "^(END|CRASH|HANG)`t" } | ForEach-Object { $_.Split("`t")[1] })
    @($Begun | Where-Object { $Closed -notcontains $_ })
}
function Close-Group($State, $Kind) {
    $Lines = Read-Lines $State
    if ($Lines | Where-Object { $_ -like "DONE`t*" }) { $State.Done = $true; return }
    $Unfinished = Get-Unfinished $Lines
    if ($Unfinished.Count -eq 0) {
        # Died before a scenario began: the known crash at startup, or a broken build. Tried again, not hidden.
        $State.StartFailures++
        Add-Content $State.Results "START_$Kind`tprocess ended before a scenario began`t$($State.Log)" -Encoding UTF8
        if ($State.StartFailures -ge 3) { $State.Done = $true; $State.Broken = $true; return }
    }
    foreach ($Id in $Unfinished) { Add-Content $State.Results "$Kind`t$Id`t$($State.Log)" -Encoding UTF8; $State.Crashes++ }
    if ($State.Crashes -gt $MaxCrashes) { $State.Done = $true; $State.Broken = $true; return }
    $State.Process = $null
}

$States = foreach ($GroupName in $Group) {
    # The game deals out a group's scenarios before it filters them, so a filtered run is not split.
    $ShardCount = if ($Filter) { 1 } else { [int][Math]::Ceiling($Counts[$GroupName] / $ScenariosPerProcess) }
    foreach ($Shard in 0..($ShardCount - 1)) {
        $Name = if ($ShardCount -gt 1) { "$GroupName$($Shard + 1)" } else { $GroupName }
        @{ Name = $Name; Group = $GroupName; Shard = $Shard; ShardCount = $ShardCount; Results = "$Run\$Name.txt"; Launch = 0; Process = $null; Done = $false; Broken = $false; Crashes = 0; StartFailures = 0 }
    }
}
$States = @($States)
try {
    while ($States | Where-Object { -not $_.Done }) {
        $Running = @($States | Where-Object { $_.Process -and -not $_.Done }).Count
        foreach ($State in $States | Where-Object { -not $_.Done }) {
            if (-not $State.Process) { if ($Running -lt $Parallel) { Start-Group $State; $Running++ }; continue }
            if ($State.Process.HasExited) { Close-Group $State 'CRASH'; continue }
            $Size = if (Test-Path $State.Results) { (Get-Item $State.Results).Length } else { 0 }
            if ($Size -ne $State.LastSize) { $State.LastSize = $Size; $State.LastChange = Get-Date; $State.Loading = $false }
            $Limit = if ($State.Loading) { $StartSeconds } else { $HangSeconds }
            if (((Get-Date) - $State.LastChange).TotalSeconds -gt $Limit) { $State.Process.Kill(); $State.Process.WaitForExit(); Close-Group $State 'HANG' }
        }
        Start-Sleep -Milliseconds 500
    }
}
finally {
    foreach ($State in $States) { if ($State.Process -and -not $State.Process.HasExited) { $State.Process.Kill() } }
}

$Report = New-Object System.Collections.Generic.List[string]
$Passed = 0; $Bad = 0
foreach ($State in $States) {
    $Lines = Read-Lines $State
    $GroupPassed = @($Lines | Where-Object { $_ -match "^END`t.*`tPASS`t" }).Count
    $Failures = @($Lines | Where-Object { $_ -match "^END`t.*`tFAIL`t|^CRASH`t|^HANG`t|^START_" })
    $Passed += $GroupPassed; $Bad += $Failures.Count
    if ($State.Broken) { $Bad++; $Report.Add("$($State.Name): GAVE UP, not every scenario ran") }
    $Report.Add("$($State.Name): passed=$GroupPassed bad=$($Failures.Count) launches=$($State.Launch)")
    foreach ($Line in $Failures) {
        $Report.Add("  " + $Line.Replace("`t", '  '))
        if ($Line -match "^(CRASH|START_CRASH)`t.*`t(.+)$" -and (Test-Path $Matches[2])) {
            $Log = Get-Content $Matches[2]
            $First = ($Log | Select-String -Pattern 'Fatal error|Assertion failed|Unhandled Exception|=== Critical error' | Select-Object -First 1).LineNumber
            if ($First) { $Log[($First - 1)..([Math]::Min($First + 24, $Log.Count - 1))] | Where-Object { $_.Trim() } | ForEach-Object { $Report.Add("      " + ($_ -replace '^\[[^\]]*\]\[[^\]]*\]', '')) } }
        }
    }
}
$Verdict = if ($Bad -eq 0 -and $Passed -gt 0) { 'PASS' } else { 'FAIL' }
if ($SelfTest) {
    # The planted stale pointer must crash the game; anything else means that the suite is blind.
    $Caught = @($States | ForEach-Object { Read-Lines $_ } | Where-Object { $_ -match "^CRASH`tSelfTest" }).Count
    $Verdict = if ($Caught -gt 0) { 'PASS' } else { 'FAIL' }
    $Report.Add("self test: planted stale pointer caught=$Caught")
}
$Report.Add("RTS_CRASH_SUITE RESULT $Verdict passed=$Passed bad=$Bad seconds=$([int]((Get-Date) - $Started).TotalSeconds) folder=$Run")
$Report | Out-File "$Run\report.txt" -Encoding utf8
$Report
if ($Verdict -eq 'PASS') { exit 0 } else { exit 1 }
