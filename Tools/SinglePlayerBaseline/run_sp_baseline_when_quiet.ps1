# Waits until no Unreal editor or game process is running on this PC, then records a baseline label.
# Use it when another session's editor would disturb the timings.
#
# usage: powershell -File run_sp_baseline_when_quiet.ps1 -Label <name> [-MaxWaitHours 20] [-Runs 3] [-Minutes 12]
param(
	[Parameter(Mandatory = $true)][string]$Label,
	[double]$MaxWaitHours = 20,
	[int]$Runs = 3,
	[int]$Minutes = 12
)
$Deadline = (Get-Date).AddHours($MaxWaitHours)
$QuietChecks = 0
while ($QuietChecks -lt 3) {
	if ((Get-Date) -gt $Deadline) { Write-Output "GAVE_UP still busy after $MaxWaitHours hours"; exit 2 }
	$Busy = @(Get-Process | Where-Object { $_.ProcessName -like 'UnrealEditor*' -or $_.ProcessName -like 'RTS_Survival*' })
	# Three empty checks a minute apart: a gap between two runs of another baseline does not count as quiet.
	if ($Busy.Count -eq 0) { $QuietChecks++ } else { $QuietChecks = 0 }
	Start-Sleep -Seconds 60
}
Write-Output "QUIET at $((Get-Date).ToString('s')); recording $Label"
& (Join-Path $PSScriptRoot 'run_sp_baseline.ps1') -Label $Label -Runs $Runs -Minutes $Minutes
