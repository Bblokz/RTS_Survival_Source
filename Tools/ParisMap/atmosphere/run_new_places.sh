#!/bin/bash
# run_new_places.sh prepare   copies the saved Coop_Paris to my test map and writes the cameras of the 14 new places (terrain round 7), plus those of others:
#                             Saved/Paris/atmo/new/more_views.txt, line 1 "x,y,z,pitch,yaw;...", line 2 names.  No editor.  Run it after every team has placed its parts.
#                             Also TMP_ParisAtmoOpen with the new fog and the torn smoke (needs atmo_build.py only=fogtry, fogtryshape, smoketry; a commandlet, about 4 minutes).
# run_new_places.sh           the pictures, normal settings.  Start it with: run_locked.py gpu paris-atmosphere --debuggame --wait 900 -- <Git>/usr/bin/bash.exe <this file>
export MSYS_NO_PATHCONV=1 BIN=DebugGame
R=D:/UE5Projects/RTS_Survival; A=$R/Source/Tools/ParisMap/atmosphere; W=$R/Saved/Paris/atmo/new; S=$R/Saved/PerfAudit/Shots; M=Content/RTS_Survival/Maps/COOP; mkdir -p $W
if [ "$1" = prepare ]; then
  cp $R/$M/Coop_Paris.umap $R/$M/TMP_ParisAtmo.umap && cmp $R/$M/Coop_Paris.umap $R/$M/TMP_ParisAtmo.umap || exit 1
  python - "$W" <<'P'
import json, math, os, re, sys
W = sys.argv[1]
d = json.load(open(W + "/../placed.json"))
names = [m.group(1) for m in (re.match(r"\| (\w+)", q) for q in open(W + "/../replan.md")) if m and m.group(1) != "Effect"]
at = {s["name"]: (s["x"], s["y"], s["z"]) for s in d["smoke"]}
at.update({f["key"]: f["at"] for f in d["fires"]})
c, k = math.cos(math.radians(58)), math.sin(math.radians(58))
views = ["%.0f,%.0f,%.0f,-58,-90" % (at[n][0], at[n][1] + 5000 * c, at[n][2] + 5000 * k) for n in names]
f = next(f for f in d["fires"] if f["key"] == "SouthCorner")
x, y, z, _ = f["flames"][0]
a, b = math.radians(32), math.radians(f["yaw"] + 142)
views.append("%.0f,%.0f,%.0f,-32,%.1f" % (x - 1900 * math.cos(a) * math.cos(b), y - 1900 * math.cos(a) * math.sin(b), z + 1900 * math.sin(a), f["yaw"] + 142))
names.append("SouthCorner_near")
# the ground fog in the courts: the same seven views on all three maps; FogKleber is terrain's picture 10_kleber
fog = {"FogKleber": (11000, -10500, 4200, 58), "FogCourtSouth": (-13800, 19000, 4200, 58), "FogRiver": (-800, 12600, 4800, 55), "FogChamp": (-15500, -4800, 4600, 55),
       "FogBank": (4400, 12600, 4200, 58), "FogEdge": (23600, 17600, 4200, 58), "FogEnd": (1200, -34800, 4200, 58)}      # the shape: river bank, where the old one is lowest over the ground, where it is most wrong inside the play area
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/atmosphere")
import numpy as np, atmo_fog_gen
shots = ["%d,%.0f,%.0f,%d,-90" % (x, y + h / math.tan(math.radians(q)), float(atmo_fog_gen.ground(np.array([x]), np.array([y]))[0][0]) + h, -q) for x, y, h, q in fog.values()]
open(W + "/fog_views.txt", "w").write(";".join(shots) + "\n" + " ".join(fog) + "\n")
views += shots
names += list(fog)
if os.path.exists(W + "/more_views.txt"):
    more = open(W + "/more_views.txt").read().splitlines()
    views += [v for v in more[0].split(";") if v]
    names += more[1].split()
assert len(views) == len(names)
open(W + "/views.txt", "w").write(";".join(views) + "\n" + " ".join(names) + "\n")
print(len(names), "views:", " ".join(names))
P
  [ $? = 0 ] || exit 1
  bash $A/run_cmdlet.sh $A/atmo_court_maps.py court_maps
  for v in Open; do [ $R/$M/TMP_ParisAtmo$v.umap -nt $W/views.txt ] || { echo "NOT READY: TMP_ParisAtmo$v was not made new"; exit 1; }; done
  echo READY; exit 0
fi
exec > $W/new.txt 2>&1; date
H="t.MaxFPS 60&sg.EffectsQuality 3&sg.ShadowQuality 3&sg.PostProcessQuality 3&sg.TextureQuality 3&ShowFlag.PostProcessMaterial 0"
shots() {     # name, map, file with the views, tail of the picture names
  bash $R/Source/Tools/PerfAudit/run_gpu_probe.sh PAtmo_$1 /Game/RTS_Survival/Maps/COOP/$2 "-PerfProbeViews=$(sed -n 1p $3)" "-PerfProbeVariants=$H" -PerfProbeFov=90 -PerfProbeRepeats=1 -PerfProbeFrames=10 -PerfProbeWarmup=300 | grep "exit=\|RESULT"
  local i=0 n; for n in $(sed -n 2p $3); do mv -f $S/PAtmo_$1_view$i.png $W/$n$4.png || echo "MISSING $n$4"; i=$((i+1)); done; date
}
shots new TMP_ParisAtmo $W/views.txt ""
[ $SECONDS -lt 960 ] && shots open TMP_ParisAtmoOpen $W/fog_views.txt _open || echo "no time left: open"
