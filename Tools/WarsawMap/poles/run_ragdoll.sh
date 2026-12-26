#!/bin/sh
# Existing ragdoll harness of the project (URagdollDemoSubsystem), headless, through the lock tool.
#   run_ragdoll.sh bake                          corpse poses of the six Poles -> SquadUnits/CorpsePoses/DA_CorpsePoses_Warsaw*
#   DEV=1 in front = the Development editor
#   run_ragdoll.sh Squad_Pol_Rifles [gpu]        kills four soldiers in four ways, logs RTS_RGD; gpu = also films it
export MSYS_NO_PATHCONV=1
ROOT=D:/UE5Projects/RTS_Survival; W=$1; OUT=$ROOT/Saved/Warsaw/poles/ragdoll/$W; mkdir -p $OUT; rm -f $OUT/*
CFG=--debuggame; EXE=UnrealEditor-Win64-DebugGame-Cmd.exe; [ "$DEV" = 1 ] && CFG= && EXE=UnrealEditor-Cmd.exe
SLOT=ue; GFX=-nullrhi; [ "$2" = "gpu" ] && SLOT=gpu && GFX="-RenderOffscreen -windowed -ResX=1280 -ResY=720"
A="-RagdollDemoSquad=$W"; [ "$W" = "bake" ] && A="-RagdollPoseBake -RagdollPoseFolder=Poses -RagdollPoseMeshes=${POLES_MESHES:-$ROOT/Source/Tools/WarsawMap/poles/corpse_meshes.txt}"
python $ROOT/Source/Tools/WarsawMap/run_locked.py $SLOT poles $CFG --wait 600 -- "C:/Program Files/Git/usr/bin/timeout.exe" 900 "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" \
  $ROOT/RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall -game -unattended -nop4 "-ini:Game:[StartupActions]:bAddPacks=False" \
  -nosound $GFX -DisablePlugins=Fab -benchmark -fps=30 "-ExecCmds=r.TextureStreaming 0" -RagdollDemo "-RagdollDemoDir=$OUT" "-RagdollDemoAt=16796,-15808" $A -abslog=$OUT/run.log > $OUT/slot.txt 2>&1
echo "exit $?"; grep -a -E "RTS_RG[DCP]|Error:.*(Ragdoll|Pose|StaticMesh|SavePackage)" $OUT/run.log | sed 's/^.*Display: //' | cut -c1-260 | tail -${LINES_MAX:-60}
