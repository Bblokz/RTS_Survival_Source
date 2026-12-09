# Runs -InfantryVeterancyValidate headless on the DebugGame build (Units/Squads/Tests/InfantryVeterancy): two German and
# a Soviet infantry squad are promoted through all 5 levels; per level it checks the level-up behaviour, the soldier stat
# bonuses, the health bar rank icon and the promotion effect (one pooled Niagara component per promoted player squad,
# pictured from the game's camera), then re-runs the reinforcement re-init and checks no bonus was lost.
# Hold Saved/AgentLocks/debuggame_build.lockdir. Screenshots: Saved/InfantryVeterancyTest.
param(
    [string]$Log = "$PSScriptRoot\..\..\..\Saved\Logs\InfantryVeterancyValidate.log"
)
$Engine = "D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe"
$Project = "D:\UE5Projects\RTS_Survival\RTS_Survival.uproject"
$Arguments = @(
    $Project, "/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall", "-game", "-unattended", "-nosound",
    "-windowed", "-ResX=1280", "-ResY=720", "-DisablePlugins=Fab", "-NoLiveCoding",
    "-InfantryVeterancyValidate", "-abslog=$Log"
)
$Process = Start-Process -FilePath $Engine -ArgumentList $Arguments -PassThru
if (-not $Process.WaitForExit(600000))
{
    "TIMEOUT: the run is still going after 10 minutes (pid $($Process.Id)); check the log"
}
Select-String -Path $Log -Pattern "RTS_INFVET_TEST (CHECK|RESULT)" | ForEach-Object { $_.Line -replace '^\[[^\]]*\]\[[^\]]*\]', '' }
