[CmdletBinding()]
param(
    [ValidateSet('All','Unit','Profile','Crew','Roster','Nomadic','Mission','Skirmish','Team','Menu','Victory','Chaos','Tutorial','Berlin','Intro','Campaign','FirstMission','FrozenLake','MarderStugMission','OderWarthe','PripyatMe410','2ndOreMountains')]
    [string]$Suite = 'All',
    [string]$Stage,
    [ValidateRange(1,2147483647)][int]$ChaosSeed = 4219,
    [switch]$FixedTeamStep,
    [switch]$StrictMissionAI,
    [ValidateRange(1,8)][int]$Speed = 1,
    [ValidateRange(1,600)][int]$Frames = 10,
    [ValidateRange(1,86400)][int]$TimeoutSeconds = 10800,
    [ValidateRange(1,128)][int]$RosterShards = 1,
    [ValidateRange(0,127)][int]$RosterIndex = 0
)
$ErrorActionPreference = 'Stop'
if ($RosterIndex -ge $RosterShards -or ($Suite -ne 'Roster' -and $RosterShards -gt 1)) {
    throw 'Select Roster for sharding and use a zero-based shard index.'
}
if (-not $Stage) { $Stage = "$PSScriptRoot\..\..\..\Saved\GCStressStage\Windows" }
$Exe = (Resolve-Path "$Stage\RTS_Survival\Binaries\Win64\RTS_SurvivalShippingGCStress-Win64-Shipping.exe").Path
$Root = (Resolve-Path "$PSScriptRoot\..\..\..").Path
$Run = Join-Path $Root "Saved\GCStressRuns\$(Get-Date -Format yyyyMMdd-HHmmss)-$PID"
New-Item -ItemType Directory -Path $Run | Out-Null
$Maps = '/Game/RTS_Survival/Maps/UnitTests'
$Cases = [ordered]@{
    Menu = @("/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame -RTSMenuFlowTest -RTSMapSmokeTestSeconds=120", "RTS_MAP_SMOKE_TEST RESULT PASS map=Ger_IntroMission ")
    Victory = @("/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin -RTSMapSmokeTest -RTSMapSmokeTestVictory -RTSMapSmokeTestSeconds=90", "RTS_MAP_SMOKE_TEST RESULT PASS scenario=victory_round_trip map=StartGame ")
    Chaos = @("$Maps/UT_Nomadics -RTSChaos -RTSChaosSeed=$ChaosSeed", "RTS_CHAOS RESULT PASS checks_passed=[1-9].*checks_failed=0 dispatches=[1-9]")
    Tutorial = @("/Game/RTS_Survival/Maps/AA_StartGameTutorial/RTS_GameStartTutorial -RTSMapSmokeTest -RTSMapSmokeTestSeconds=150", "RTS_MAP_SMOKE_TEST RESULT PASS map=RTS_GameStartTutorial ")
    Unit = @("$Maps/UT_Nomadics -RTSGCUnitOnly", 'RTS_GC cycles=20 failures=0')
    Profile = @("$Maps/UT_Nomadics -RTSGCProfile -NoSteam", "RTS_GC profile RESULT PASS failures=0")
    Crew = @("$Maps/UT_Nomadics -RTSGCCrew", "RTS_GC crew RESULT PASS subjects=[1-9]", "vehicle")
    Roster = @("$Maps/UT_Nomadics -RTSRunUnitRosterTests -RTSUnitRosterShard=$RosterIndex -RTSUnitRosterShardCount=$RosterShards",
        'RTS_UNIT_ROSTER_RESULT PASS .*failed=0 total=[1-9]')
    Nomadic = @("$Maps/UT_Nomadics -RTSRunNomadicBxpTests",
        'RTS_NOMADIC_BXP_TEST_RESULT PASS .*bxp_passed=[1-9].*unit_attempted=[1-9].*unit_failed=0', 'nomadic')
    Mission = @("$Maps/UT_EnemyAI -RTSRunEnemyAITests -RTSEnemyAITestGCCycles=10",
        'RTS_ENEMY_AI_TEST_RESULT PASS passed=[1-9].*failed=0', 'enemy')
    Skirmish = @("$Maps/RTS_ToCopySmall -SkirmishBreak",
        'RTS_SKIRMISH_BREAK RESULT PASS .*checks_passed=[1-9].*checks_failed=0', 'skirmish')
    Team = @("$Maps/RTS_ToCopySmall -TeamWeaponQualityValidate -TWQualityAt=16796,-15808 -TWQualitySearchCm=0",
        'RTS_TWQC RESULT PASS passed=[1-9].*failed=0', 'team','infantry')
}
$Missions = @("Intro","Berlin","FirstMission","FrozenLake","MarderStugMission","OderWarthe","PripyatMe410","2ndOreMountains")
foreach ($Mission in $Missions) {
    $Map = if ($Mission -eq "Intro") { "Ger_IntroMission" } else { "Ger_$Mission" }
    $Cases[$Mission] = @("/Game/RTS_Survival/Maps/GerMissions/$Map -RTSMapSmokeTest -RTSMapSmokeTestSeconds=150",
        "RTS_MAP_SMOKE_TEST RESULT PASS map=$Map ")
}
if ($RosterShards -eq 1) {
    $Cases.Roster += 'vehicle','infantry'
}

$Failed = @()
foreach ($Name in $Cases.Keys) {
    $CampaignCase = $Suite -eq "Campaign" -and $Name -in $Missions
    if ($Suite -ne "All" -and $Name -ne $Suite -and -not $CampaignCase) { continue }
    $Case = $Cases[$Name]
    $Log = "$Run\$Name.log"
    $Arguments = @($Case[0], '-RTSTestExitOnComplete', "-RTSGCFrames=$Frames",
        '-unattended -nop4 -nosound -RenderOffscreen -windowed -ResX=640 -ResY=360 -NoSplash -NoCrashDialog',
        ('-abslog="{0}"' -f $Log), ('-UserDir="{0}\{1}"' -f $Run,$Name))
    if ($Name -in @("Nomadic","Roster") -and $Speed -gt 1) {
        $Arguments += "-RTSGCSpeed=$Speed"
    }
    if ($Name -eq "Team" -and $FixedTeamStep) {
        $Arguments += "-benchmark -fps=30"
    }
    Write-Output "Running $Name with log $Log"
    $Process = Start-Process -FilePath $Exe -ArgumentList $Arguments -WorkingDirectory (Split-Path $Exe) -WindowStyle Hidden -PassThru
    if (-not $Process.WaitForExit($TimeoutSeconds * 1000)) {
        $Process.Kill()
        $Process.WaitForExit()
        Write-Warning "$Name timed out"
        $Failed += $Name
        continue
    }
    $Required = @($Case[1],'RTS_GC cycles=[1-9]')
    if ($Name -eq "Chaos") { $Required += "RTS_CHAOS BEGIN map=UT_Nomadics seed=$ChaosSeed " }
    if ($Name -eq "Victory") {
        $Required += "RTS_MAP_SMOKE_TEST begin map=Ger_Berlin ", "RTS_MAP_SMOKE_TEST victory_triggered",
            "RTS_MAP_SMOKE_TEST victory_continue_pressed", "RTS_MAP_SMOKE_TEST begin map=StartGame "
    }
    if ($Name -eq "Menu") {
        $Required += "RTS_MAP_SMOKE_TEST begin map=StartGame ", "RTS_MAP_SMOKE_TEST begin map=RTS_FactionSelection "
    }
    if ($Name -eq "Unit") { $Required += "RTS_GC weapons=[1-9]","RTS_GC abilities=[1-9]","RTS_GC subtypes=","RTS_GC reinforcement slots=" }
    foreach ($Category in ($Case | Select-Object -Skip 2)) {
        $Required += "RTS_GC sample=$Category "
    }
    $Lines = @()
    if (Test-Path -LiteralPath $Log) {
        $Lines = @(Select-String -LiteralPath $Log -Pattern 'RTS_GC |RTS_CHAOS BEGIN|RTS_MAP_SMOKE_TEST (begin|victory_triggered|victory_continue_pressed)|RESULT (PASS|FAIL)|Fatal error|Unhandled Exception|Variable Name: M_StochasticDecisionTree|LogUObjectGlobals: Error: CDO Constructor.*Failed to find' | ForEach-Object Line)
    }
    $MissingAssets = @($Lines -match 'LogUObjectGlobals: Error: CDO Constructor.*Failed to find')
    if ($MissingAssets.Count) { Write-Warning "$Name has $($MissingAssets.Count) missing constructor assets. See $Log" }
    $TreeErrors = @($Lines -match 'Variable Name: M_StochasticDecisionTree')
    $MissionAIProblem = ($Name -in $Missions -or $Name -in @("Menu","Victory","Tutorial")) -and $TreeErrors.Count -gt 0
    if ($MissionAIProblem) {
        Write-Warning "$Name logged $($TreeErrors.Count) strategic AI checks without a decision tree. See $Log"
    }
    $Missing = @($Required | Where-Object { -not ($Lines -match $_) })
    $ErrorsFound = @($Lines -match 'RTS_GC FAIL|RESULT FAIL|Fatal error|Unhandled Exception')
    $Lines -match 'RESULT (PASS|FAIL)|RTS_GC (weapons|abilities)='
    $Lines -match "RTS_GC cycles=" | Select-Object -Last 1
    $ErrorsFound | Select-Object -First 12
    if ($Process.ExitCode -ne 0 -or $Missing.Count -or $ErrorsFound.Count -or ($StrictMissionAI -and $MissionAIProblem)) {
        Write-Warning "$Name failed with exit $($Process.ExitCode), missing [$Missing]"
        $Failed += $Name
    } else {
        Write-Output "PASS $Name"
    }
}
if ($Failed.Count) { throw "Failed suites [$Failed] in $Run" }
