#!/bin/bash
# first pass in Unreal that needs no new C++: still vehicles, textures, materials
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/workshop
bash ue.sh still_bake still_vehicles.py WS_MODE=bake WS_NULLRHI=-nullrhi
bash ue.sh build_tex workshop_build.py WS_STEPS=textures,materials
