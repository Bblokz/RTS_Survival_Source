# Packages the plain RTS_Survival Shipping build ($env:RR_ARCHIVE, default E:\RR_test\Shipping): build + cook + stage + pak + archive.
# Map list = every map the game opens (menus, campaign, missions, survival, intro cinematic) + the unit test maps.
# Cook exit 25 (handled ensures during the cook) still leaves usable cooked content: re-stage with -skipcook.
# Log: E:\RR_test\logs\package_shipping.log
param([switch]$SkipBuild, [switch]$SkipCook)
$ErrorActionPreference = 'Continue'
$Uat = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Build\BatchFiles\RunUAT.bat'
$Project = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject'
$Archive = $env:RR_ARCHIVE
if (-not $Archive) { $Archive = 'E:\RR_test\Shipping' }
$LogDir = 'E:\RR_test\logs'
New-Item -ItemType Directory -Force $LogDir | Out-Null
$Maps = @(
  '/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame',
  '/Game/RTS_Survival/FactionSelection/RTS_FactionSelection',
  '/Game/RTS_Survival/Maps/AA_StartGameTutorial/RTS_GameStartTutorial',
  '/Game/RTS_Survival/Maps/AA_StartGameTutorial/RTS_MechanicsTutorial',
  '/Game/RTS_Survival/Maps/Campaign/RTS_WorldCampaign',
  '/Game/RTS_Survival/Maps/Campaign/EnemyMapObjects/EnemyItem_WismutPlateau',
  '/Game/RTS_Survival/Maps/Campaign/EnemyMapObjects/Field_BerlinKanal',
  '/Game/RTS_Survival/Maps/Campaign/EnemyMapObjects/Field_DesertFelsentor',
  '/Game/RTS_Survival/Maps/Campaign/EnemyMapObjects/Field_OreViadukt',
  '/Game/RTS_Survival/Maps/Campaign/EnemyObjProcedural/EnemyObjProcedural_0',
  '/Game/RTS_Survival/Maps/Cinematics/RTS_IntroCinematic_1976',
  '/Game/RTS_Survival/Maps/GerMissions/Ger_2ndOreMountains',
  '/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin',
  '/Game/RTS_Survival/Maps/GerMissions/Ger_DestroyT35',
  '/Game/RTS_Survival/Maps/GerMissions/Ger_FirstMission',
  '/Game/RTS_Survival/Maps/GerMissions/Ger_FrozenLake',
  '/Game/RTS_Survival/Maps/GerMissions/Ger_IntroMission',
  '/Game/RTS_Survival/Maps/GerMissions/Ger_MarderStugMission',
  '/Game/RTS_Survival/Maps/GerMissions/Ger_OderWarthe',
  '/Game/RTS_Survival/Maps/GerMissions/Ger_PripyatMe410',
  '/Game/RTS_Survival/Maps/GerMissions/Ger_Trains',
  '/Game/RTS_Survival/Maps/GerMissions/Ger_UralShieldWall',
  '/Game/RTS_Survival/Maps/GerMissions/RedLine',
  '/Game/RTS_Survival/Maps/GerMissions/Ger_FrankfurtOder',
  '/Game/RTS_Survival/Maps/GerMissions/Ger_LumberMill',
  '/Game/RTS_Survival/Maps/COOP/Coop_Lobby',
  '/Game/RTS_Survival/Maps/COOP/Coop_Berlin',
  '/Game/RTS_Survival/Maps/Skirmish/SK_Domruine',
  '/Game/RTS_Survival/Maps/Skirmish/SK_Greenhouse',
  '/Game/RTS_Survival/Maps/Skirmish/SK_Kursk',
  '/Game/RTS_Survival/Maps/Skirmish/SK_Spreeinsel',
  '/Game/RTS_Survival/Maps/Skirmish/SK_Wrack',
  '/Game/RTS_Survival/SurvivalMode/Maps/SM_Desert_01',
  '/Game/RTS_Survival/SurvivalMode/Maps/SM_Kessel_01',
  # Test maps for the test executables (harmless for players: nothing opens them).
  '/Game/RTS_Survival/Maps/UnitTests/UT_Nomadics',
  '/Game/RTS_Survival/Maps/UnitTests/UT_EnemyAI',
  '/Game/RTS_Survival/Maps/UnitTests/UT_Stability',
  '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall',
  '/Game/RTS_Survival/Maps/TestCover/TestCover',
  # Skirmish map: no menu opens it yet; the skirmish AI suites and -SkirmishMapSmoke run on it in the test exe.
  '/Game/RTS_Survival/Maps/Skirmish/SK_Leitungsbruch'
) -join '+'
# Test-only assets a test spawns by path (the four-player skirmish test's turret); no map or Blueprint references them.
# BuildCookRun has no -CookDir switch of its own: the cook commandlet gets it through -AdditionalCookerOptions.
$CookDirs = @(
  'D:\UE5Projects\RTS_Survival\Content\RTS_Survival\Blueprints\Turrets\StandaloneTurrets\RusBallTurret'
) -join '+'
$Common = @("-project=$Project", '-noP4', '-platform=Win64', '-clientconfig=Shipping', '-target=RTS_Survival',
  '-stage', '-pak', '-archive', "-archivedirectory=$Archive", "-map=$Maps", "-AdditionalCookerOptions=-CookDir=$CookDirs", '-unattended', '-utf8output', '-nocompileeditor', '-nocompileuat')
$Args1 = @('BuildCookRun') + $Common
if ($SkipCook) { $Args1 += '-skipcook' } else { $Args1 += '-cook' }
"=== start $(Get-Date -Format s) skipbuild=$SkipBuild skipcook=$SkipCook" | Out-File -Append -Encoding utf8 "$LogDir\package_shipping.log"
if (-not $SkipBuild) {
  # Built apart from RunUAT: its own build step fails when another session is compiling, -WaitMutex waits for it.
  $Build = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Build\BatchFiles\Build.bat'
  & cmd /c "`"$Build`" RTS_Survival Win64 Shipping -Project=`"$Project`" -WaitMutex -NoHotReload >> `"$LogDir\package_shipping.log`" 2>&1"
  $BuildCode = $LASTEXITCODE
  "=== build exit $BuildCode $(Get-Date -Format s)" | Out-File -Append -Encoding utf8 "$LogDir\package_shipping.log"
  if ($BuildCode) { exit $BuildCode }
}
& cmd /c "`"$Uat`" $($Args1 -join ' ') >> `"$LogDir\package_shipping.log`" 2>&1"
$Code = $LASTEXITCODE
"=== first pass exit $Code $(Get-Date -Format s)" | Out-File -Append -Encoding utf8 "$LogDir\package_shipping.log"
if ($Code -eq 25) {
  $Args2 = @('BuildCookRun') + $Common + @('-skipcook')
  & cmd /c "`"$Uat`" $($Args2 -join ' ') >> `"$LogDir\package_shipping.log`" 2>&1"
  $Code = $LASTEXITCODE
  "=== restage exit $Code $(Get-Date -Format s)" | Out-File -Append -Encoding utf8 "$LogDir\package_shipping.log"
}
exit $Code
