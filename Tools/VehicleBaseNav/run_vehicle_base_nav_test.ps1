# Runs -VehicleBaseNavValidate headless on the DebugGame build
# (code: Navigation/VehicleNavFootprint/Tests/VehicleBaseNavTestSubsystem.cpp, map tests only, never in Shipping).
# Builds a German base on open ground (HQ + socket platform, breakthrough HQ, refinery, barracks, Flak 88 pit and
# bunker), checks the vehicle navmeshes around it, then drives 18 light to heavy tanks across it while a factory deploys
# on their routes and the HQs train vehicles. Fails when a hull gets 40 cm inside a building or a trained unit is stuck.
# Hold Saved/AgentLocks/debuggame_build.lockdir while this runs (it locks the DebugGame DLL).
# Usage: powershell -File run_vehicle_base_nav_test.ps1 [-Map <path>] [-At "X,Y"] [-Log <path>] [-PreviewShotOnly]
param(
    [string]$Map = "/Game/RTS_Survival/Maps/UnitTests/UT_Nomadics",
    [string]$At = "",
    [int]$TimeoutMinutes = 15,
    [string]$Log = "",
    # Only the placement preview marker screenshot (Saved/VehicleBaseNavTest/preview_markers_hq.png), ~1 min.
    [switch]$PreviewShotOnly
)
$OutDir = "D:\UE5Projects\RTS_Survival\Saved\VehicleBaseNavTest"
New-Item -ItemType Directory -Force $OutDir | Out-Null
if ($Log -eq "") { $Log = "$OutDir\validate_$(Get-Date -Format HHmmss).log" }
$Engine = "D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe"
$Project = "D:\UE5Projects\RTS_Survival\RTS_Survival.uproject"
$Arguments = @(
    $Project, $Map, "-game", "-unattended", "-nosound", "-RenderOffscreen",
    "-windowed", "-ResX=1280", "-ResY=720", "-DisablePlugins=Fab,BpGeneratorUltimate", "-NoLiveCoding",
    "-VehicleBaseNavValidate", "-abslog=$Log"
)
if ($At -ne "") { $Arguments += "-VehicleBaseNavAt=$At" }
if ($PreviewShotOnly) { $Arguments += "-VehicleBaseNavPreviewShotOnly" }
$Process = Start-Process -FilePath $Engine -ArgumentList $Arguments -PassThru
if (-not $Process.WaitForExit($TimeoutMinutes * 60000))
{
    "TIMEOUT: still running after $TimeoutMinutes minutes (pid $($Process.Id)); not killed, check the log"
}
else
{
    "EXIT $($Process.ExitCode)"
}
"LOG $Log"
Select-String -Path $Log -Pattern "RTS_VEHICLE_BASE_NAV (START|CHECK|RESULT|NOTE|vehicle|repaths|obstacle|new unit)|unit .* left the building" |
    ForEach-Object { $_.Line }
