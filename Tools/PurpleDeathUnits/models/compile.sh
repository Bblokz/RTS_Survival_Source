#!/bin/bash
# Compiles the materials of the units for the game (SM6) without the graphics card; a bad shader is reported only here. usage: bash compile.sh Crawler Ram ...
R=D:/UE5Projects/RTS_Survival; HERE=$R/Source/Tools/PurpleDeathUnits/models; LOG=$R/Saved/PurpleFaction/units/models/Logs/compile.log
if [ -z "$PDU_INSIDE" ]; then
  export PDU_INSIDE=1
  exec E:/Python11/python.exe $R/Source/Tools/ParisMap/run_locked.py ue pd-unit-models --wait 60 --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" $HERE/compile.sh "$@"
fi
export PATH=/usr/bin:/mingw64/bin:$PATH MSYS_NO_PATHCONV=1
INI=""; SECTIONS=""; n=0; NAMES=""; PATHS=""
for u in Shared "$@"; do for f in $R/Content/RTS_Survival/Units/PurpleDeath/$u/M*_PD_*.uasset; do
  case $u/$f in Shared/*/M_PD_UnitSkin.uasset|Shared/*/M_PD_PodGlass.uasset|Shared/*/M_PD_GlassVein.uasset) ;; Shared/*) continue;; esac              # the others in Shared belong to somebody else
  n=$((n+1)); INI="$INI${INI:+,}[PDUnit$n]:Map=$f"; SECTIONS="$SECTIONS${SECTIONS:++}PDUnit$n"; NAMES="$NAMES $(basename $f .uasset)"; PATHS="$PATHS /Game/RTS_Survival/Units/PurpleDeath/$u/$(basename $f .uasset)"
done; done
if [ -z "$PDU_READ" ]; then PART=${LOG%.log}_part.log; rm -f $LOG $PART    # PDU_READ=1 with PDU_INSIDE=1: judge the last log again, no run
  while read -r mod rest; do                         # a few short runs that skip the 2100 packages the project starts with, see subset.py
    D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe $R/RTS_Survival.uproject -run=DerivedDataCache -fill -TargetPlatform=Windows \
      -SubsetMod=$mod -SubsetTarget=$rest -MAPINISECTION=$SECTIONS "-ini:Editor:$INI" "-LogCmds=LogMaterial Verbose" -unattended -nosplash -nullrhi -nosound -NoLiveCoding \
      -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$PART > /dev/null 2>&1 < /dev/null
    echo "compile: subset $mod $rest: $(grep -acE "Loading \([0-9]+\)" $PART) packages, $(date +%H:%M:%S)"
    cat $PART >> $LOG; rm -f $PART
  done < <(E:/Python11/python.exe $HERE/subset.py $PATHS | tr -d '\r')
fi
E="Failed to compile|Default Material will be used in game|Missing function input|Missing function output|error X[0-9]|\.ush.*error|error:"
grep -aE "$E" $LOG | cut -c1-400 | sort -u | head -20
BAD=$(grep -acE "$E" $LOG); ASKED=$(grep -aoE "[0-9]+ packages to load from command line" $LOG | cut -d' ' -f1 | sort -u); SEEN=0
for m in $NAMES; do                                                                     # an instance without shaders of its own uses the set of its master, so being loaded is enough
  if grep -aqE "Loading \([0-9]+\) .*/$m\.uasset" $LOG; then SEEN=$((SEEN+1)); else echo "compile: $m NOT LOADED"; fi
done
for m in M_PD_UnitSkin M_PD_PodGlass M_PD_GlassVein M_PDG_SpecimenGlass M_PDG_VolcanicGlass; do
  case "$m$(echo " $NAMES " | sed 's/MI_PD_\(MortarBloom\|Burster\)_Glass//g') " in *Specimen*_Glass\ *|*Volcanic*_Plate*|M_PD_UnitSkin*|M_PD_PodGlass*|M_PD_GlassVein*) ;; *) continue;; esac
  k=$(grep -aoE "(Loaded shaders for|Saved shaders for) [^ ]*$m .*" $LOG | grep -aoE "key hash: [0-9a-f]+" | sort -u | wc -l); echo "compile: $m shader sets ready: $k"
  [ $k -gt 0 ] || BAD=$((BAD+1))
done
echo "compile: $n files, asked '$ASKED', loaded $SEEN, errors=$BAD"
[ "$BAD" = 0 ] && [ "$SEEN" = "$n" ] && [ "$ASKED" = "$n" ] && echo COMPILE_OK || echo COMPILE_BAD
