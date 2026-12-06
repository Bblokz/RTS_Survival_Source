# Runs a long unattended memory soak in the Shipping map-test build and writes an HTML leak report.
#
# The game runs -RTSSoak: the soak bot plays the human side (harvesters, new buildings, expansions, training,
# attacks), the mission is restarted when it ends, and UMemoryLogSubsystem writes RTSMemLog.csv (+ _classes.csv).
# This script also samples the process from outside (private bytes, working set, handles, GPU memory) into
# external.csv, so a native or driver leak shows even where the game's own counters miss it.
#
# usage: powershell -File run_memory_soak_rrtest.ps1 [-Fast] [-Minutes 180] [-Map /Game/...] [-Package E:\RR_test\Soak]
#        [-Speed 1] [-ReloadEveryMinutes 0] [-FullGCSeconds 600] [-WarmupMinutes 15] [-NullRHI]
#        [-MaxArmy 40] [-WaveSize 10] [-WaveSeconds 150] [-Config Shipping|Development]
# -Fast compresses a long session for quick iteration: game speed 4, a map reload every 6 real minutes, bigger and
# more frequent waves, a full GC every 2 minutes, 45 minutes in all (~3 game hours, ~7 reloads). Explicit
# parameters override the preset. Its verdict is the report's per-reload rows (same point after every load).
# Output: E:\RR_test\soak\<timestamp>\ (game log, CSVs, RTSMemLog_report.html)
param(
  [int]$Minutes = 180,
  [string]$Map = '/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin',
  [string]$Package = 'E:\RR_test\Soak',
  [int]$ReloadEveryMinutes = 0,
  [int]$Seed = 1337,
  # Forced full GC + class counts this often; the report's trend uses those rows (use 120 for a short check run).
  [int]$FullGCSeconds = 600,
  # Skipped at the start of the report's trend (use 2 for a short check run).
  [int]$WarmupMinutes = 15,
  [switch]$NullRHI,
  # Game speed (global time dilation) once the bot has started the game.
  [double]$Speed = 1,
  [int]$MaxArmy = 40,
  [int]$WaveSize = 10,
  # Game seconds between attack waves.
  [int]$WaveSeconds = 150,
  [switch]$Fast,
  # Development runs the Development exe of the same target (staged next to the Shipping one, same cooked content)
  # with -llm: the sampler then writes RTSMemLog_llm.csv (memory per LLM tag at every forced GC) and the report
  # ranks the tags that grow per reload. LLM is compiled out of Shipping.
  [ValidateSet('Shipping', 'Development')]
  [string]$Config = 'Shipping',
  # Enemy and player variants: difficulty button, army units the bot trains, an extra skirmish AI (player 3).
  [ValidateSet('NewToRTS', 'Normal', 'Hard', 'Brutal', 'Ironman')]
  [string]$Difficulty = 'Normal',
  [ValidateSet('mixed', 'infantry', 'armor', 'air')]
  [string]$Train = 'mixed',
  # Personality:BuildFocus[:strike], e.g. Aggressive:TankLover; empty = none.
  [string]$Skirmish = '',
  # Audio stays on by default: sound playback is part of what a real session allocates.
  [switch]$NoSound
)
$ErrorActionPreference = 'Stop'
if ($Fast) {
  $Preset = @{ Minutes = 45; Speed = 4; ReloadEveryMinutes = 6; FullGCSeconds = 120; WarmupMinutes = 3;
    MaxArmy = 60; WaveSize = 12; WaveSeconds = 90 }
  foreach ($Name in $Preset.Keys) {
    if (-not $PSBoundParameters.ContainsKey($Name)) { Set-Variable -Name $Name -Value $Preset[$Name] }
  }
}
$ExeName = if ($Config -eq 'Development') { 'RTS_SurvivalShippingMapTests.exe' } else {
  'RTS_SurvivalShippingMapTests-Win64-Shipping.exe' }
$Exe = Get-ChildItem -Path $Package -Recurse -Filter $ExeName |
  Where-Object { $_.FullName -match 'Binaries\\Win64' } | Select-Object -First 1
if (-not $Exe) { throw "No $ExeName under $Package (run package_soak_rrtest.ps1 first; copy the Development exe in)." }
$Stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$OutDir = "E:\RR_test\soak\$Stamp"
New-Item -ItemType Directory -Force "$OutDir\userdir" | Out-Null
$MemCsv = "$OutDir\RTSMemLog.csv"
$GameArgs = @($Map, '-RTSSoak', "-RTSSoakMinutes=$Minutes", "-RTSSoakSeed=$Seed",
  "-RTSSoakReloadMinutes=$ReloadEveryMinutes", "-RTSSoakSpeed=$($Speed.ToString([Globalization.CultureInfo]::InvariantCulture))", "-RTSSoakMaxArmy=$MaxArmy",
  "-RTSSoakWaveSize=$WaveSize", "-RTSSoakWaveSeconds=$WaveSeconds", "-RTSMemLogFile=$MemCsv", '-RTSMemLogSeconds=30',
  "-RTSMemLogFullGCSeconds=$FullGCSeconds", "-UserDir=$OutDir\userdir", "-abslog=$OutDir\game.log", '-log',
  '-windowed', '-ResX=1280', '-ResY=720',
  # No modal dialogs: a crash (e.g. a pure virtual call) writes its callstack + dump and exits instead of waiting
  # for an OK click that never comes.
  '-unattended')
$GameArgs += "-RTSSoakDifficulty=$Difficulty", "-RTSSoakTrain=$Train"
if ($Skirmish) { $GameArgs += "-RTSSoakSkirmish=$Skirmish" }
if ($NoSound) { $GameArgs += '-nosound' }
if ($Config -eq 'Development') { $GameArgs += '-llm' }
if ($NullRHI) { $GameArgs += '-NullRHI' }
"exe=$($Exe.FullName)`nargs=$($GameArgs -join ' ')" | Out-File -Encoding utf8 "$OutDir\run.txt"
Write-Host "Soak output: $OutDir"
$Process = Start-Process -FilePath $Exe.FullName -ArgumentList $GameArgs -PassThru
# Hard stop well after the game's own end, in case it hangs on exit.
$Deadline = (Get-Date).AddMinutes($Minutes + 30)
$External = "$OutDir\external.csv"
'real_s,private_mb,working_set_mb,handles,threads,gpu_used_mb' | Out-File -Encoding utf8 $External
$Start = Get-Date
$HasNvidiaSmi = [bool](Get-Command nvidia-smi -ErrorAction SilentlyContinue)
while (-not $Process.HasExited -and (Get-Date) -lt $Deadline) {
  try {
    $Process.Refresh()
    $GpuMb = ''
    if ($HasNvidiaSmi) {
      $GpuMb = (& nvidia-smi --query-gpu=memory.used --format=csv,noheader,nounits | Select-Object -First 1).Trim()
    }
    $Seconds = [int]((Get-Date) - $Start).TotalSeconds
    "{0},{1:F1},{2:F1},{3},{4},{5}" -f $Seconds, ($Process.PrivateMemorySize64 / 1MB),
      ($Process.WorkingSet64 / 1MB), $Process.HandleCount, $Process.Threads.Count, $GpuMb |
      Out-File -Append -Encoding utf8 $External
    # The game writes a CSV row every 30 s; ten silent minutes means it hangs (a dialog, a deadlock).
    if ($Seconds -gt 600 -and (Test-Path $MemCsv) -and
        ((Get-Date) - (Get-Item $MemCsv).LastWriteTime).TotalMinutes -gt 10) {
      Write-Host "STALL: $MemCsv not written for 10 minutes; stopping the game."
      "stalled at real_s=$Seconds" | Out-File -Append -Encoding utf8 "$OutDir\run.txt"
      break
    }
  } catch { }
  Start-Sleep -Seconds 30
}
if (-not $Process.HasExited) {
  Write-Host 'Game did not exit in time; stopping it.'
  Stop-Process -Id $Process.Id -Force
}
$Python = (Get-Command python -ErrorAction SilentlyContinue).Source
if ($Python -and (Test-Path $MemCsv)) {
  & $Python "$PSScriptRoot\memory_soak_report.py" $MemCsv --external $External --warmup-minutes $WarmupMinutes
}
Select-String -Path "$OutDir\game.log" -Pattern 'RTS_SOAK RESULT|RTS_SOAK summary' | Select-Object -Last 3 |
  ForEach-Object { $_.Line }
Write-Host "Report: $OutDir\RTSMemLog_report.html"
