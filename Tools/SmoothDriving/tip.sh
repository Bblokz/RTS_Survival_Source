#!/bin/bash
# tip.sh <label> : vehicles put down inside each other (stack) and on their side (tip), old (0) against new (3). DebugGame, headless.
cd /d/UE5Projects/RTS_Survival; export MSYS_NO_PATHCONV=1; O=D:/UE5Projects/RTS_Survival/Saved/SmoothDrive/runs/tip_$1; mkdir -p $O
B=/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle; BR=$B/Ger_Medium/Brumbar/Ger_Vehicle_Brummbar.Ger_Vehicle_Brummbar_C
MIX="$BR+$B/Ger_Heavy/Tiger/Ger_Vehicle_TigerE.Ger_Vehicle_TigerE_C+$B/Ger_ArmoredCar/Puma/Ger_ArmoredCar_Puma.Ger_ArmoredCar_Puma_C"
E="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe"
one(){ local l=$O/$1_$2_$4.log; python Source/Tools/ParisMap/run_locked.py ue tip-$1-$2-$4 --wait 60 --debuggame -- "C:/Program Files/Git/bin/bash.exe" -c "\"$E\" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/UT_RunningGear -game -unattended -nosound -nop4 -nosplash -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -nullrhi -benchmark -fps=${FPS:-60} -RunningGearTest -RGMode=spawn -RGCount=24 -RGAt=0,25000 $3 -RGUnit=$5 -ini:Engine:[ConsoleVariables]:RTS.VehicleTipping=$4 -abslog=$l > /dev/null 2>&1" > /dev/null 2>&1; }
for v in 0 3; do one stack brumm -RGStack $v $BR & one stack mix -RGStack $v $MIX & one tip mix -RGTip $v $MIX & done; wait
grep -HoE "stackend.*|Fatal error.*|Assertion failed.*" $O/*.log | sed 's/.*tip_[^/]*\///' > $O/summary.txt
python - $O/summary.txt <<'PY'
import re,sys,collections
g=collections.defaultdict(list)
for l in open(sys.argv[1]):
    k=l.split(":")[0]; m=dict(re.findall(r"(\w+)=([-\d.]+)",l)); g[k].append(m) if m else print("!!",l)
for k,v in sorted(g.items()):
    f=lambda n:[float(x[n]) for x in v]
    print(f"{k:24} vehicles {len(v)} on a roof {sum(h>120 for h in f('highest'))} tipped>45 {sum(t>45 for t in f('most_tilt'))} most tilt {max(f('most_tilt')):.0f} largest turn in a frame {max(f('most_turn_per_frame')):.0f} deg, tipped {max(f('tipped_s')):.1f} s, still tipped at end {sum(t>45 for t in f('end_tilt'))}")
PY
