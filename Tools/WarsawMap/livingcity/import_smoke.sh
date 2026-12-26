#!/bin/bash
# Imports the smoke recipe of atmo_build.py (9 systems, reach, warm-up) in the Development commandlet. Does not start while a file is held.
R=D:/UE5Projects/RTS_Survival; cd /d/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/livingcity; A=/d/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Warsaw/LivingCity/Atmosphere
echo "start $(powershell -NoProfile -Command 'Get-Date -Format HH:mm:ss') owner: $(powershell -NoProfile -File ../../AgentEditor/status.ps1 | head -1 | tr -d '\r')"
python - "$R" <<'P' || exit 1
import glob,sys,os
h=[]
for f in glob.glob(sys.argv[1]+"/Content/RTS_Survival/Blueprints/Environment/Warsaw/LivingCity/Atmosphere/Threads/*.uasset")+glob.glob(sys.argv[1]+"/Content/RTS_Survival/Blueprints/Environment/Warsaw/LivingCity/Atmosphere/BP_*.uasset")+glob.glob(sys.argv[1]+"/Content/RTS_Survival/Blueprints/Environment/Warsaw/LivingCity/Atmosphere/NET_*.uasset"):
    try: open(f,"r+b").close()
    except OSError: h.append(os.path.basename(f))
print("held",len(h),h[:4]); sys.exit(bool(h))
P
export DEV=1 WAIT=30 WIDTH=260 LINES_MAX=12
sh run_headless.sh $R/Source/Tools/WarsawMap/livingcity/atmo_build.py atmo "only=threads,reach,warm" | tail -12
grep -aq "DONE atmo.*errors: 0" $R/Saved/Warsaw/livingcity/logs/atmo.log || { echo "SMOKE HAD ERRORS"; exit 1; }
ls -la --time-style=+%H:%M:%S $A/Threads/NS_*.uasset | awk '{print $6,$7}' | sed 's/\/d.*\///'
echo "end $(powershell -NoProfile -Command 'Get-Date -Format HH:mm:ss')"
