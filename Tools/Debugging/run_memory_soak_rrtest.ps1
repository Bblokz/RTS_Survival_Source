# Runs a long unattended memory soak in the Shipping map-test build and writes an HTML leak report.
#
# The game runs -RTSSoak: the soak bot plays the human side (harvesters, new buildings, expansions, training,
# attacks), the mission is restarted when it ends, and UMemoryLogSubsystem writes RTSMemLog.csv (+ _classes.csv).
# This script also samples the process from outside (private bytes, working set, handles, GPU memory) into
# external.csv, so a native or driver leak shows even where the game's own counters miss it.
#
# usage: powershell -File run_memory_soak_rrtest.ps1 [-Minutes 180] [-Map /Game/...] [-Package E:\RR_test\Soak]
#        [-ReloadEveryMinutes 0] [-FullGCSeconds 600] [-WarmupMinutes 15] [-NullRHI]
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
  # Audio stays on by default: sound playback is part of what a real session allocates.
  [switch]$NoSound
)
$ErrorActionPreference = 'Stop'
$Exe = Get-ChildItem -Path $Package -Recurse -Filter 'RTS_SurvivalShippingMapTests*.exe' |
  Where-Object { $_.FullName -match 'Binaries\\Win64' } | Select-Object -First 1
if (-not $Exe) { throw "No RTS_SurvivalShippingMapTests exe under $Package (run package_soak_rrtest.ps1 first)." }
$Stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$OutDir = "E:\RR_test\soak\$Stamp"
New-Item -ItemType Directory -Force "$OutDir\userdir" | Out-Null
$MemCsv = "$OutDir\RTSMemLog.csv"
$GameArgs = @($Map, '-RTSSoak', "-RTSSoakMinutes=$Minutes", "-RTSSoakSeed=$Seed",
  "-RTSSoakReloadMinutes=$ReloadEveryMinutes", "-RTSMemLogFile=$MemCsv", '-RTSMemLogSeconds=30',
  "-RTSMemLogFullGCSeconds=$FullGCSeconds", "-UserDir=$OutDir\userdir", "-abslog=$OutDir\game.log", '-log',
  '-windowed', '-ResX=1280', '-ResY=720',
  # No modal dialogs: a crash (e.g. a pure virtual call) writes its callstack + dump and exits instead of waiting
  # for an OK click that never comes.
  '-unattended')
if ($NoSound) { $GameArgs += '-nosound' }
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
