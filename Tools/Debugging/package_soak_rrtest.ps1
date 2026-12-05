# Packages the Shipping map-test executable (RTS_SurvivalShippingMapTests: Shipping config + the soak bot, memory
# log and smoke tests) with only the maps a memory soak needs. Output: $env:RR_ARCHIVE, default E:\RR_test\Soak.
# The cook uses the Development editor DLL: rebuild the editor first when UPROPERTY headers changed since it was
# built, or the cooked packages get the old layout (see the shipping test campaign notes).
# Cook exit 25 (handled ensures during the cook) still leaves usable cooked content: re-stage with -skipcook.
# Log: E:\RR_test\logs\package_soak.log
param([switch]$SkipBuild, [switch]$SkipCook, [string[]]$ExtraMaps = @())
$ErrorActionPreference = 'Continue'
$Uat = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Build\BatchFiles\RunUAT.bat'
$Project = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject'
$Archive = $env:RR_ARCHIVE
if (-not $Archive) { $Archive = 'E:\RR_test\Soak' }
$LogDir = 'E:\RR_test\logs'
$Log = "$LogDir\package_soak.log"
New-Item -ItemType Directory -Force $LogDir | Out-Null
$Maps = (@(
  '/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame',
  '/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin'
) + $ExtraMaps) -join '+'
$Common = @("-project=$Project", '-noP4', '-platform=Win64', '-clientconfig=Shipping',
  '-target=RTS_SurvivalShippingMapTests', '-stage', '-pak', '-archive', "-archivedirectory=$Archive", "-map=$Maps",
  '-unattended', '-utf8output', '-nocompileeditor')
$Args1 = @('BuildCookRun') + $Common
if (-not $SkipBuild) { $Args1 += '-build' }
if ($SkipCook) { $Args1 += '-skipcook' } else { $Args1 += '-cook' }
"=== start $(Get-Date -Format s) skipbuild=$SkipBuild skipcook=$SkipCook maps=$Maps" | Out-File -Append -Encoding utf8 $Log
& cmd /c "`"$Uat`" $($Args1 -join ' ') >> `"$Log`" 2>&1"
$Code = $LASTEXITCODE
"=== first pass exit $Code $(Get-Date -Format s)" | Out-File -Append -Encoding utf8 $Log
if ($Code -eq 25) {
  $Args2 = @('BuildCookRun') + $Common + @('-skipcook')
  & cmd /c "`"$Uat`" $($Args2 -join ' ') >> `"$Log`" 2>&1"
  $Code = $LASTEXITCODE
  "=== restage exit $Code $(Get-Date -Format s)" | Out-File -Append -Encoding utf8 $Log
}
exit $Code
