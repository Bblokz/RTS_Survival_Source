# Offscreen DebugGame run of the AbilityPreview test, limited to one short ability: it walks to the commander screen,
# hovers the second kit row (screenshot Saved/AbilityPreviewTest/00_commander_row_hovered.png) and previews one ability.
# Check nvidia-smi first (an offscreen run next to a full GPU crashed an editor) and that no UnrealBuildTool runs.
param([string]$Only = "GA_GerSpiesInfiltration", [int]$ResX = 1920, [int]$ResY = 1080)
$Log = "$PSScriptRoot\..\..\..\Saved\CommanderUIDesigns\capture_run.log"
$Engine = "D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame.exe"
$Project = "D:\UE5Projects\RTS_Survival\RTS_Survival.uproject"
$Arguments = @($Project, "/Game/RTS_Survival/FactionSelection/RTS_FactionSelection", "-game", "-RenderOffscreen",
    "-ResX=$ResX", "-ResY=$ResY", "-ForceRes", "-windowed", "-unattended", "-NoLiveCoding", "-DisablePlugins=Fab",
    "-AbilityPreviewTest", "-AbilityPreviewTestOnly=$Only", "-abslog=$Log")
$Process = Start-Process -FilePath $Engine -ArgumentList $Arguments -PassThru
$Finished = $Process.WaitForExit(900000)
if (-not $Finished) { "TIMEOUT pid $($Process.Id) window '$($Process.MainWindowTitle)'" }
"EXIT $($Process.ExitCode)"
Select-String -Path $Log -Pattern "RTS_ABILITY_PREVIEW_TEST|CHECK|FAIL|commander selection is missing" | Select-Object -Last 40 | ForEach-Object { $_.Line }
