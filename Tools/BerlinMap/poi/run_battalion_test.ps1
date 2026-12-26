# Runs -BattalionValidate headless on Ger_Berlin with the DebugGame editor build (code:
# RTS_Survival/Enemy/BattalionMuster/Tests/BattalionTestSubsystem.cpp, compiled where RTS_WITH_MAP_TESTS is on).
# Checks both heavy tank battalions from the harbour to their attack, and the health of the Me 410 and Horten 229.
param(
    [string]$Map = "/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin",
    [int]$TimeoutMinutes = 45,
    [string]$Log = "D:\UE5Projects\RTS_Survival\Saved\BattalionTest\validate_$(Get-Date -Format HHmmss).log"
)
New-Item -ItemType Directory -Force (Split-Path $Log) | Out-Null
$Engine = "D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe"
$Arguments = @("D:\UE5Projects\RTS_Survival\RTS_Survival.uproject", $Map, "-game", "-unattended", "-nosound", "-nullrhi",
    "-DisablePlugins=Fab,BpGeneratorUltimate", "-NoLiveCoding", "-BattalionValidate", "-abslog=$Log")
$Process = Start-Process -FilePath $Engine -ArgumentList $Arguments -PassThru
if (-not $Process.WaitForExit($TimeoutMinutes * 60000))
{
    "TIMEOUT: still running after $TimeoutMinutes minutes (pid $($Process.Id)); not killed, check the log"
}
"LOG $Log"
Select-String -Path $Log -Pattern "RTS_BATTALION_TEST|BATTALION_MUSTER" | ForEach-Object { $_.Line }
