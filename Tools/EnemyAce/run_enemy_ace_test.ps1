# Runs -EnemyAceValidate (code: RTS_Survival/Enemy/Ace/Tests, compiled only where RTS_WITH_MAP_TESTS is on).
# Kill ring and escape, then destroyed on the way, then the console command with player tanks. No build may run meanwhile; with
# -DebugGame also hold Saved/AgentLocks/debuggame_build.lockdir.
# Usage: powershell -File run_enemy_ace_test.ps1 [-NoGraphics] [-DebugGame]
#   Renders offscreen and saves screenshots. -NoGraphics skips the GPU, but then the kill ring and visibility checks fail: the fog
#   of war needs a renderer, without it Soviet turrets never see a target. -DebugGame uses the DebugGame editor.
param(
    [string]$Map = "/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall",
    [int]$TimeoutMinutes = 8,
    [switch]$NoGraphics,
    [switch]$DebugGame
)
$OutDir = "D:\UE5Projects\RTS_Survival\Saved\EnemyAceTest"
if (Test-Path "$OutDir\HOLD.txt") { "HELD: $(Get-Content "$OutDir\HOLD.txt")"; exit 0 }
New-Item -ItemType Directory -Force $OutDir | Out-Null
$Log = "$OutDir\validate_$(Get-Date -Format HHmmss).log"
$Editor = if ($DebugGame) { "UnrealEditor-Win64-DebugGame-Cmd.exe" } else { "UnrealEditor-Cmd.exe" }
$Engine = "D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\$Editor"
$Render = if ($NoGraphics) { @("-nullrhi", "-benchmark", "-fps=30") } else { @("-RenderOffscreen", "-windowed", "-ResX=1920", "-ResY=1080", "-ForceRes") }
$Arguments = @("D:\UE5Projects\RTS_Survival\RTS_Survival.uproject", $Map, "-game", "-unattended", "-nosound",
    "-DisablePlugins=Fab", "-NoLiveCoding", "-EnemyAceValidate", "-abslog=$Log") + $Render
$Process = Start-Process -FilePath $Engine -ArgumentList $Arguments -PassThru
if (-not $Process.WaitForExit($TimeoutMinutes * 60000))
{
    "TIMEOUT: still running after $TimeoutMinutes minutes (pid $($Process.Id)); not killed, check the log"
}
"LOG $Log"
Select-String -Path $Log -Pattern "RTS_ACE" | ForEach-Object { $_.Line }
