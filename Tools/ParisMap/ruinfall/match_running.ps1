# Exit 1 while any two-player match runs on this PC (two at once find each other's host); waits up to -Seconds for its end.
param([int]$Seconds = 0)
$End = (Get-Date).AddSeconds($Seconds)
while ($true) {
	$Other = @(Get-CimInstance Win32_Process -Filter "Name like 'UnrealEditor%'" | Where-Object { $_.CommandLine -like '*-CoopBerlinPlay*' })
	if ($Other.Count -eq 0) { exit 0 }
	if ((Get-Date) -ge $End) { "another match runs: $($Other.ProcessId -join ' ')"; exit 1 }
	Start-Sleep 15
}
