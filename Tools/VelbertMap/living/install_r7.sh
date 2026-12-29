#!/bin/bash
# install_r7.sh   ONLY in an install window that names vel-living. Puts the round 7 set into use: three dull foil shapes, chimney cowl with smoke, window lamp, new plan (66 foil pieces, train 2 off the stair).
# Afterwards terrain runs place.py as usual and rebuilds navigation. Steam and stump smoke: only when r7/smoke_fix.txt says so (names of effects for VEL_FX, see trial.py).
export MSYS_NO_PATHCONV=1; unset VEL_LIV_OUT VEL_LIV_TRIAL
grep -q vel-living V:/RR_Velbert/locks/install_window.txt 2>/dev/null || { echo "no install window for vel-living, nothing changed"; exit 3; }
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/VelbertMap; L=V:/RR_Velbert/living; B=$L/r7/before; C=$R/Content/RTS_Survival/Blueprints/Environment/Velbert/Living; set -e
NEW=FoilSnag,FoilFlat,FoilWire,ChimneyCowl,WindowLamp,TarpCorner,PostRag,Reeds; FX=HouseSmoke; [ -e $L/r7/smoke_fix.txt ] && { FX=$FX,$(cat $L/r7/smoke_fix.txt); export VEL_PALER=1; }
mkdir -p $B/files; cp -n $L/plan.json $L/fbx/info.json $L/test/motion_report.json $L/test/FoilSnag.npz $L/textures/T_VEL_LIV_*.png $L/fbx/SM_VEL_LIV_FoilSnag*.FBX $B/files/
cp -n $C/Meshes/SM_VEL_LIV_FoilSnag.uasset $C/Materials/T_VEL_LIV_*.uasset $C/BP_VEL_LIV_FoilSnag.uasset $C/Fx/NS_VEL_LIV_Steam.uasset $C/Fx/NS_VEL_LIV_EmberSmoke.uasset $B/files/
python $T/living/textures.py
python $T/run_locked.py preview vel-living -- D:/Blender/BlenderSoftware/4.0/blender.exe -b --factory-startup --python $T/living/generate.py -- $NEW | grep "^LIV"
python $T/living/pose.py $NEW
VEL_DEV=1 VEL_ONLY=textures,meshes,fx,props VEL_KINDS=$NEW VEL_FX=$FX bash $T/living/run_cmdlet.sh build.py build_r7 render | tee $L/logs/install_r7.txt
grep -q "DONE errors: 0" $L/logs/install_r7.txt && ! grep -q "Error saving" $L/logs/build_r7.log || { echo "BUILD FAILED, plan.json not changed"; exit 1; }
cp $L/r7/plan.json $L/plan.json; echo "living: round 7 installed"
