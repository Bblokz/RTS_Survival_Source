# Stops only the two games of the newest (or given) Berlin play run, found by its run id.
param([string]$Run = (Get-ChildItem D:\UE5Projects\RTS_Survival\Saved\Multiplayer\berlin\play -Directory | Sort-Object LastWriteTime | Select-Object -Last 1).Name)
Get-CimInstance Win32_Process -Filter "Name like 'UnrealEditor%' or Name like 'RTS_Survival%'" | Where-Object { $_.CommandLine -match "NetSmokeRunId=$Run" } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force; "stopped $($_.ProcessId)" }
