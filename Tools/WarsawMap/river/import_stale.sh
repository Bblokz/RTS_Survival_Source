#!/bin/bash
# import_stale.sh <logname>   Imports every mesh whose FBX is newer than its asset, the mud and sludge materials and BP_WAR_Sludge, as soon as no game or
# editor holds these files; afterwards compares the dates on disk. Waits at most 90 minutes for that.
cd D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/river
F=D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawRiver/FBX; U=D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Warsaw/River
stale() { for f in $F/*.fbx; do n=$(basename $f .fbx); [ $f -nt $U/Meshes/$n.uasset ] && echo $n; done; }
held() { python -B - $(stale) <<'P'
import sys
U = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Warsaw/River/"
n = 0
for f in ["Meshes/" + m for m in sys.argv[1:]] + ["Materials/MI_WAR_RIV_Mud", "Materials/M_WAR_RIV_Sludge", "Materials/MI_WAR_RIV_SludgeFlow", "Blueprints/BP_WAR_Sludge"]:
    try:
        open(U + f + ".uasset", "r+b").close()                               # opens for writing, writes nothing: fails while a game or editor holds the file
    except FileNotFoundError:
        pass
    except OSError:
        n += 1
print(n)
P
}
for i in $(seq 360); do H=$(held | tr -d '\r'); [ "$H" = 0 ] && break; [ $((i % 8)) = 1 ] && echo "$H files held $(date +%H:%M:%S)"; sleep 15; done
echo "files free after $i tries $(date +%H:%M:%S)"; START=$(date +%s); L=$(stale | tr '\n' ','); echo "stale: $L"
WR_STAGES=mat,sludge,mesh,holes,bp WR_ONLY=MI_WAR_RIV_Mud,BP_WAR_Sludge,$L sh ue.sh ue_import.py $1 | grep -vE "OK tris|run_locked"
echo "still stale: $(stale | tr '\n' ' ')"
for a in Materials/MI_WAR_RIV_Mud Materials/MI_WAR_RIV_SludgeFlow Blueprints/BP_WAR_Sludge; do [ $(stat -c %Y $U/$a.uasset) -ge $START ] && echo "saved $a" || echo "NOT SAVED $a"; done
echo "Error saving lines: $(grep -ac 'Error saving' D:/UE5Projects/RTS_Survival/Saved/Warsaw/river/$1.log)"; date
