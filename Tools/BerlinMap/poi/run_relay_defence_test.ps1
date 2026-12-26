# Runs -RelayDefenceValidate headless on Ger_Berlin with the DebugGame editor build (code:
# RTS_Survival/Missions/Berlin/Relay/Tests/RelayDefenceTestSubsystem.cpp, compiled where RTS_WITH_MAP_TESTS is on).
# Checks that patrols and attack waves defend the relay bunker while the player holds it; BerlinMissionScripting.md 22.4.
param(
    [string]$Map = "/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin",
    [int]$TimeoutMinutes = 15,
    [string]$Log = "D:\UE5Projects\RTS_Survival\Saved\RelayDefenceTest\validate_$(Get-Date -Format HHmmss).log"
)
New-Item -ItemType Directory -Force (Split-Path $Log) | Out-Null
$Engine = "D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe"
$Arguments = @("D:\UE5Projects\RTS_Survival\RTS_Survival.uproject", $Map, "-game", "-unattended", "-nosound", "-nullrhi",
    "-DisablePlugins=Fab,BpGeneratorUltimate", "-NoLiveCoding", "-RelayDefenceValidate", "-abslog=$Log")
$Process = Start-Process -FilePath $Engine -ArgumentList $Arguments -PassThru
if (-not $Process.WaitForExit($TimeoutMinutes * 60000))
{
    "TIMEOUT: still running after $TimeoutMinutes minutes (pid $($Process.Id)); not killed, check the log"
}
"LOG $Log"
Select-String -Path $Log -Pattern "RTS_RELAY_TEST|BERLIN_RELAY" | ForEach-Object { $_.Line }
