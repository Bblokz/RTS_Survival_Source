#!/bin/sh
# match_slot.sh <game switches>: INSIDE a ue slot. 75 (try again later) when somebody else's match has begun meanwhile.
R=D:/UE5Projects/RTS_Survival
powershell.exe -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/ParisMap/ruinfall/match_running.ps1 || exit 75
exec powershell.exe -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/ParisMap/mission/play_paris.ps1 -Case ${CASE:-Play} -Map real -Blind guest -Minutes ${MINUTES:-17} -Extra "$1"
