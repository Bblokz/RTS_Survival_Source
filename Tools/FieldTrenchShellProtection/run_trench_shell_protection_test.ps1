# Runs the trench shell protection test headless (UTrenchShellProtectionTestSubsystem, map tests only).
# Needs a DebugGame (or Development) editor build that contains the subsystem.
#   .\run_trench_shell_protection_test.ps1 [-Configuration Development]
# Exit code 0 only when the log has RTS_TRENCH_SHELL_TEST RESULT PASS and both real shells burst on the earth bank.
param([string]$Configuration = 'DebugGame')

$Engine = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64'
$Exe = if ($Configuration -eq 'Development') { "$Engine\UnrealEditor-Cmd.exe" } else { "$Engine\UnrealEditor-Win64-DebugGame-Cmd.exe" }
$Project = (Resolve-Path "$PSScriptRoot\..\..\..\RTS_Survival.uproject").Path
$OutputDirectory = Join-Path (Split-Path $Project) ('Saved\TrenchShellProtectionTest\' + (Get-Date -Format 'yyyyMMdd_HHmmss'))
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
$Log = Join-Path $OutputDirectory 'trench_shell_protection.log'

$Arguments = @("`"$Project`"", '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall', '-game', '-unattended', '-nop4',
	'-nosound', '-nosplash', '-nullrhi', '-DisablePlugins=Fab,BpGeneratorUltimate', '-TrenchShellProtectionTest',
	'"-LogCmds=LogProjectileWallPass Verbose"', "`"-abslog=$Log`"")
Write-Output "== Trench shell protection -> $Log"
$Process = Start-Process -FilePath $Exe -ArgumentList $Arguments -PassThru -WindowStyle Hidden
if (-not $Process.WaitForExit(600000)) { $Process.Kill() }

if (-not (Test-Path $Log)) { Write-Output 'RTS_TRENCH_SHELL_TEST RESULT FAIL reason=no_log'; exit 1 }
$Lines = Select-String -Path $Log -Pattern 'RTS_TRENCH_SHELL_TEST|RTS_TRENCH_BANK'
$Lines | ForEach-Object { $_.Line.Substring($_.Line.IndexOf('RTS_TRENCH_')) }
$BankBursts = @($Lines | Where-Object { $_.Line -match 'RTS_TRENCH_BANK' }).Count
if ($BankBursts -ne 2) { Write-Output "FAIL: $BankBursts of 2 shells burst on the bank"; exit 1 }
if (@($Lines | Where-Object { $_.Line -match 'RESULT PASS' }).Count -eq 1) { exit 0 }
Write-Output "FAIL, see $Log"
exit 1
