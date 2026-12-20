#!/bin/bash
# Waits (up to 25 min) until no process runs this project, so the game DLL can be replaced.
for i in $(seq 1 300); do
 n=$(powershell -NoProfile -Command "@(Get-CimInstance Win32_Process -Filter \"Name like 'UnrealEditor%'\" | Where-Object { \$_.CommandLine -match 'RTS_Survival\.uproject' }).Count" | tr -d '\r\n ')
 [ "$n" = "0" ] && { echo free; exit 0; }; sleep 5
done; echo "still busy"; exit 1
