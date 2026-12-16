# Records a baseline label only while no other Unreal editor or game process runs on this PC.
# Waits for a quiet PC before every run, and records a run again when another Unreal process started during it.
# Do not start any Unreal process from the session that runs this (not even a short headless script).
#
# usage: powershell -File run_sp_baseline_when_quiet.ps1 -Label <name> [-MaxWaitHours 20] [-Runs 3] [-Minutes 12]
param(
	[Parameter(Mandatory = $true)][string]$Label,
	[double]$MaxWaitHours = 20,
	[int]$Runs = 3,
	[int]$Minutes = 12
)
& (Join-Path $PSScriptRoot 'run_sp_baseline.ps1') -Label $Label -Runs $Runs -Minutes $Minutes -RequireQuiet -MaxWaitHours $MaxWaitHours
exit $LASTEXITCODE
