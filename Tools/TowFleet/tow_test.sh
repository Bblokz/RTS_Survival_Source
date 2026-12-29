#!/bin/bash
# tow_test.sh <label> <0|1> <Tank_X:Squad_Y[,...]> [more test args] : tows guns over flat ground and hills and prints the numbers.
# 0 is the old sway, 1 the carriage physics. MAPS="flat" for one of them, NULL=1 without pictures. About a minute per gun.
LABEL=$1; MODE=$2; TOWS=$3; shift 3; P=${TOW_PROJECT:-V:/RR_TowBuild}; cd $P; mkdir -p Saved/Tow; export MSYS_NO_PATHCONV=1
EXE=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe
one() { # name map args
  N=$1; MAP=$2; shift 2; L=$P/Saved/Tow/${LABEL}_$N; mkdir -p $L
  PIC=(-RenderOffscreen -windowed -ResX=1280 -ResY=720 "-TWQualityDir=$L" "-ExecCmds=r.TextureStreaming 0"); [ "$NULL" = 1 ] && PIC=(-nullrhi)
  timeout 2700 $EXE $P/RTS_Survival.uproject $MAP -game -unattended -nop4 -nosound -DisablePlugins=Fab -benchmark -fps=30 "${PIC[@]}" \
    -TeamWeaponQualityValidate -TWQualitySquads=None "-TWQualityTows=$TOWS" "-dpcvars=RTS.TowPhysics=$MODE,RTS.TowPhysics.Trace=${TRACE:-0}" \
    "$@" -abslog=$L.log > /dev/null 2>&1; echo "exit $?" > $L.exit; }
case "${MAPS:-flat hills}" in *flat*) one flat /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall -TWQualityAt=16796,-15808 "$@" & ;; esac
case "${MAPS:-flat hills}" in *hills*) one hills /Game/RTS_Survival/Maps/GerMissions/Ger_FirstMission -TWQualitySearchCm=80000 "$@" & ;; esac
wait
for m in ${MAPS:-flat hills}; do L=Saved/Tow/${LABEL}_$m.log; echo "=== $LABEL $m $(cat ${L%.log}.exit)"
  grep -hE "RTS_TWQC (RESULT|check=FAIL)|Fatal error|Assertion failed|The carriage of" $L | sed 's/.*RTS_TWQC //' | cut -c1-260
  grep -hE "phase=(tow|retow)_drive wheels tyre" $L | sed 's/.*subject=//' | cut -c1-260; done
