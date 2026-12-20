param(
	[ValidateSet('Opening','Alarm','Relay','Grants','Supply','Loss','Win','Return','All')][string]$Case = 'All',
	[ValidateSet('NewToRTS','Normal','Hard','Brutal','Ironman')][string]$Difficulty = 'Normal',
	[ValidateSet('Breakthrough','Strike','Italian','GerBreakthroughDoctrine','GerStrikeDivision','GerItalianFaction')][string]$HostFaction = 'Breakthrough',
	[ValidateSet('Breakthrough','Strike','Italian','GerBreakthroughDoctrine','GerStrikeDivision','GerItalianFaction')][string]$GuestFaction = 'Strike',
	[ValidateSet('Camo','Red','Green','Purple','Orange','Teal','White')][string]$EnemyColor = 'Camo',
	[ValidateSet('Balanced','Aggressive','Defensive','Steamroller')][string]$Personality = 'Balanced',
	[ValidateRange(1,240)][int]$Minutes = 45,
	[switch]$SkipOpening
)
$ErrorActionPreference = 'Stop'
$Cases = if ($Case -eq 'All') { 'Opening','Alarm','Relay','Grants','Supply','Loss','Win','Return' } else { $Case }
$Failures = @()
foreach ($Scenario in $Cases) {
	& (Join-Path $PSScriptRoot 'play_coop_berlin.ps1') -Check -Case $Scenario -Difficulty $Difficulty -HostFaction $HostFaction -GuestFaction $GuestFaction -EnemyColor $EnemyColor -Personality $Personality -Minutes $Minutes -SkipOpening:$SkipOpening
	if ($LASTEXITCODE -ne 0) { $Failures += $Scenario }
}
if ($Failures.Count) { Write-Error "Berlin failed for $($Failures -join ', ')" }
exit 0
