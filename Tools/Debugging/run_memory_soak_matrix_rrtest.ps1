# Runs several compressed memory soaks one after another, each with a different enemy setup (map, difficulty, an
# extra skirmish AI) and a different army the bot trains, then writes one summary table over all of them.
#
# usage: powershell -File run_memory_soak_matrix_rrtest.ps1 [-Minutes 30] [-ReloadEveryMinutes 5]
#        [-Config Shipping|Development] [-Only name1,name2] [-IncludeMissionMaps]
# Each run: run_memory_soak_rrtest.ps1 -Fast with the variant's switches (output in E:\RR_test\soak\<stamp>\).
# Summary: E:\RR_test\soak\matrix_<stamp>.html (memory_soak_matrix_summary.py).
param(
  [int]$Minutes = 30,
  [int]$ReloadEveryMinutes = 5,
  [ValidateSet('Shipping', 'Development')]
  [string]$Config = 'Shipping',
  [string[]]$Only = @(),
  # Also run the mission-gated maps (Oder-Warthe, Frozen Lake, Ore Mountains): their missions lock training until a
  # story step, so the bot only watches the map and the enemy there. Their content must be in the soak cook.
  [switch]$IncludeMissionMaps
)
$ErrorActionPreference = 'Stop'
$Missions = '/Game/RTS_Survival/Maps/GerMissions'
# Name, map, extra run_memory_soak_rrtest.ps1 parameters.
$Variants = @(
  @{ Name = 'berlin_hard_armor'; Map = "$Missions/Ger_Berlin"; Args = @{ Difficulty = 'Hard'; Train = 'armor' } },
  @{ Name = 'berlin_brutal_infantry_skirmish'; Map = "$Missions/Ger_Berlin";
     Args = @{ Difficulty = 'Brutal'; Train = 'infantry'; Skirmish = 'Aggressive:InfantryAndArmoredCars' } },
  @{ Name = 'berlin_normal_mixed_strike_skirmish'; Map = "$Missions/Ger_Berlin";
     Args = @{ Difficulty = 'Normal'; Train = 'mixed'; Skirmish = 'Steamroller:HeavyTankRoller:strike' } },
  @{ Name = 'berlin_hard_air_turtle_skirmish'; Map = "$Missions/Ger_Berlin";
     Args = @{ Difficulty = 'Hard'; Train = 'air'; Skirmish = 'Defensive:Turtle' } },
  @{ Name = 'berlin_normal_infantry_balanced_skirmish'; Map = "$Missions/Ger_Berlin";
     Args = @{ Difficulty = 'Normal'; Train = 'infantry'; Skirmish = 'Balanced:TankLover' } }
)
if ($IncludeMissionMaps) {
  $Variants += @(
    @{ Name = 'oderwarthe_normal_mixed'; Map = "$Missions/Ger_OderWarthe"; Args = @{ Difficulty = 'Normal'; Train = 'mixed' } },
    @{ Name = 'frozenlake_hard_armor'; Map = "$Missions/Ger_FrozenLake"; Args = @{ Difficulty = 'Hard'; Train = 'armor' } },
    @{ Name = 'oremountains_normal_infantry'; Map = "$Missions/Ger_2ndOreMountains";
       Args = @{ Difficulty = 'Normal'; Train = 'infantry' } }
  )
}
if ($Only.Count -gt 0) { $Variants = $Variants | Where-Object { $Only -contains $_.Name } }
$MatrixStamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$RunList = "E:\RR_test\soak\matrix_$MatrixStamp.txt"
foreach ($Variant in $Variants) {
  $Before = Get-ChildItem 'E:\RR_test\soak' -Directory | ForEach-Object { $_.FullName }
  $RunArgs = $Variant.Args.Clone()
  $RunArgs['Fast'] = $true
  $RunArgs['Map'] = $Variant.Map
  $RunArgs['Minutes'] = $Minutes
  $RunArgs['ReloadEveryMinutes'] = $ReloadEveryMinutes
  $RunArgs['Config'] = $Config
  Write-Host "=== $($Variant.Name) ==="
  & "$PSScriptRoot\run_memory_soak_rrtest.ps1" @RunArgs
  $OutDir = Get-ChildItem 'E:\RR_test\soak' -Directory | Where-Object { $Before -notcontains $_.FullName } |
    Sort-Object Name | Select-Object -Last 1
  if ($OutDir) { "$($Variant.Name)`t$($OutDir.FullName)" | Out-File -Append -Encoding utf8 $RunList }
}
$Python = (Get-Command python -ErrorAction SilentlyContinue).Source
if ($Python) {
  & $Python "$PSScriptRoot\memory_soak_matrix_summary.py" $RunList --out "E:\RR_test\soak\matrix_$MatrixStamp.html"
}
