# Runs -ActionCursorIndicatorValidate on the DebugGame build
# (code: Player/ActionCursorIndicator/Tests/ActionCursorIndicatorTestSubsystem.cpp, map tests only, never in Shipping).
# Spawns a player T-34, arms Rotate Towards through the command card, checks the cursor badge shows that button's icon
# and is click-through, swaps to Attack, cancels with Esc, and checks the mouse cursor stays the plain arrow.
# Results: Saved/ActionCursorIndicatorTest/results.txt + armed_rotate_towards.png.
# Hold Saved/AgentLocks/debuggame_build.lockdir while this runs (it locks the DebugGame DLL).
# Usage: powershell -File run_action_cursor_indicator_test.ps1 [-TimeoutMinutes 5]
param(
    [int]$TimeoutMinutes = 5
)
$OutDir = "D:\UE5Projects\RTS_Survival\Saved\ActionCursorIndicatorTest"
New-Item -ItemType Directory -Force $OutDir | Out-Null
Remove-Item "$OutDir\results.txt", "$OutDir\armed_rotate_towards.png" -ErrorAction SilentlyContinue
$Log = "$OutDir\validate.log"
$Engine = "D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe"
$Project = "D:\UE5Projects\RTS_Survival\RTS_Survival.uproject"
$Arguments = @(
    $Project, "/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall", "-game", "-unattended", "-nosound",
    "-windowed", "-ResX=1280", "-ResY=720", "-DisablePlugins=Fab,BpGeneratorUltimate", "-NoLiveCoding",
    "-ActionCursorIndicatorValidate", "-abslog=$Log"
)
$Process = Start-Process -FilePath $Engine -ArgumentList $Arguments -PassThru
if (-not $Process.WaitForExit($TimeoutMinutes * 60000))
{
    "TIMEOUT: still running after $TimeoutMinutes minutes (pid $($Process.Id)); not killed, check the log"
}
"LOG $Log"
Select-String -Path $Log -Pattern "RTS_ACTION_CURSOR_TEST" | ForEach-Object { $_.Line }
