#!/bin/sh
# run_wall_rows.sh <label> : host and guest on Coop_Berlin without pictures; the host hits 36 ordinary walls and props (WallRowProbe).
# Rows land in Saved/Paris/ruins2/fall/rows/<label>_host.txt and _guest.txt. Through run_locked.py (ue).
export MSYS_NO_PATHCONV=1    # Git Bash would turn /Game into a folder of its own
R=/d/UE5Projects/RTS_Survival; F=$R/Saved/Paris/ruins2/fall; mkdir -p $F/rows
sh $R/Source/Tools/ParisMap/ruinfall/import_first.sh
# The shared runner still joins with protocol 20, which the host refuses: a copy of it with today's number.
P=$(grep -rhoE "CurrentProtocolVersion *= *[0-9]+" $R/Source/RTS_Survival --include=*.h | grep -oE "[0-9]+$" | head -1)
sed "s/RTSProtocol=20/RTSProtocol=$P/; s#\$PSScriptRoot#D:/UE5Projects/RTS_Survival/Source/Tools/Multiplayer#g" $R/Source/Tools/Multiplayer/run_net_smoke.ps1 > $F/run_net_smoke_now.ps1
FL=RTSWallRows; [ -n "$CLASS" ] && FL=RTSWallRows,RTSWallRowsClass=$CLASS      # CLASS=BP_ParisHaus_P2: only walls of that Blueprint
powershell -NoProfile -ExecutionPolicy Bypass -File D:/UE5Projects/RTS_Survival/Saved/Paris/ruins2/fall/run_net_smoke_now.ps1 -Label fall_rows_$1 -Seconds 75 -Map /Game/RTS_Survival/Maps/${MAP:-COOP/Coop_Berlin} -ExtraHostFlags $FL -ExtraClientFlags $FL > $F/rows/$1_run.txt 2>&1
tail -4 $F/rows/$1_run.txt | cut -c1-250
for s in host client; do
  sed -n 's/.*RTS_WALLROWS //p' $R/Saved/Multiplayer/fall_rows_$1/$s.log | tr -d '\r' > $F/rows/$1_$s.txt; echo "$s rows: $(wc -l < $F/rows/$1_$s.txt)"; done
grep FOUND $F/rows/$1_*.txt
