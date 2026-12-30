#!/bin/bash
# Compiles the heart's materials for the game (SM6) without the graphics card, and fills the shader cache with them. Only this shows a bad shader.
R=D:/UE5Projects/RTS_Survival; HERE=$R/Source/Tools/PurpleDeathBase/heart; LOG=$R/Saved/PurpleFaction/base/heart/compile.log
if [ -z "$PDH_INSIDE" ]; then
  export PDH_INSIDE=1
  exec E:/Python11/python.exe $R/Source/Tools/ParisMap/run_locked.py ue pd-heart --wait 90 --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" $HERE/compile.sh
fi
export PATH=/usr/bin:/mingw64/bin:$PATH MSYS_NO_PATHCONV=1; INI=""; SECTIONS=""; n=0
for f in $R/Content/RTS_Survival/Buildings/PurpleDeath/Heart/Materials/*.uasset; do n=$((n+1)); INI="$INI${INI:+,}[PDCheck$n]:Map=$f"; SECTIONS="$SECTIONS${SECTIONS:++}PDCheck$n"; done
rm -f $LOG
D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe $R/RTS_Survival.uproject -run=DerivedDataCache -fill -TargetPlatform=Windows -MAPINISECTION=$SECTIONS "-ini:Editor:$INI" "-LogCmds=LogMaterial Verbose" -unattended -nosplash -nullrhi -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
E="Failed to compile|Default Material will be used in game|Missing function input|error X[0-9]|Error:.*\.ush|\(Node "
grep -aE "$E" $LOG | cut -c1-500 | sort -u | head -20
for m in LivingHeart HeartGround HeartLoad; do grep -aqE "(Missing cached shadermap|Loaded shaders) for M_PD_$m .*(SM6|DDC)" $LOG && echo "M_PD_$m seen"; done
echo "$n files, bad lines $(grep -acE "$E" $LOG)"
