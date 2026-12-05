# Runs -NomadicConverterCardValidate headless on the DebugGame build
# (code: Units/Tanks/WheeledTank/BaseTruck/Tests/NomadicConverterCardTestSubsystem.cpp, map tests only, never in Shipping).
# A German refinery deploys, two refinery converters are built through the real option + placement clicks; checks the
# refinery's own card shows one conversion button (CustomType = converter type) for both, that clicking it
# (ActivateActionButton) toggles both, that a mixed state offers Enable, and that pack-up removes the button.
# Hold Saved/AgentLocks/debuggame_build.lockdir while this runs (it locks the DebugGame DLL).
# Usage: powershell -File run_nomadic_converter_card_test.ps1 [-AnchorX -2642 -AnchorY -4082] [-Log <path>]
param(
    [float]$AnchorX = -2642,
    [float]$AnchorY = -4082,
    [int]$TimeoutMinutes = 10,
    [string]$Log = ""
)
$OutDir = "D:\UE5Projects\RTS_Survival\Saved\ConverterCardTest"
New-Item -ItemType Directory -Force $OutDir | Out-Null
if ($Log -eq "") { $Log = "$OutDir\validate_$(Get-Date -Format HHmmss).log" }
$Engine = "D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe"
$Project = "D:\UE5Projects\RTS_Survival\RTS_Survival.uproject"
$Arguments = @(
    $Project, "/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall", "-game", "-unattended", "-nosound",
    "-windowed", "-ResX=1280", "-ResY=720", "-DisablePlugins=Fab,BpGeneratorUltimate", "-NoLiveCoding",
    "-NomadicConverterCardValidate", "-ConverterCardAnchorX=$AnchorX", "-ConverterCardAnchorY=$AnchorY",
    "-abslog=$Log"
)
$Process = Start-Process -FilePath $Engine -ArgumentList $Arguments -PassThru
if (-not $Process.WaitForExit($TimeoutMinutes * 60000))
{
    "TIMEOUT: still running after $TimeoutMinutes minutes (pid $($Process.Id)); not killed, check the log"
}
"LOG $Log"
Select-String -Path $Log -Pattern "RTS_CONVERTER_CARD_TEST (CHECK|RESULT|CLICK)" | ForEach-Object { $_.Line }
