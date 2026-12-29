#!/bin/bash
# The two low Old Town houses before and after a shell, and one salvo of the battery with its rings (old_town_houses.py again).
# usage: [MAP=<package>] [SIZE=1280x720] shots_houses.sh <name>      Output: Saved/Warsaw/mission/shots/<name>_*.png
source D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/mission/content/unreal_run.sh
NAME=$1; SIZE=${SIZE:-1920x1080}; MAP=${MAP:-/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau}
source $W/mission/one_game.sh
if [ -z "$WARSAW_IN_SLOT" ]; then
  export WARSAW_IN_SLOT=1 MAP SIZE ONLY
  queue_game python $W/run_locked.py gpu warsaw-mission --wait 240 -- "C:/Program Files/Git/usr/bin/bash.exe" $W/mission/shots_houses.sh "$NAME"
  exit $?
fi
export PATH="/usr/bin:$PATH"
SCRIPT=$(python $W/mission/old_town_houses.py again $NAME); WAY=()
L=$R/Saved/Warsaw/mission/logs/shots_$NAME
take_game
mkdir -p $R/Saved/Warsaw/mission/shots
PIE=/Script/RTS_Survival.RTSGameInstancePIEDeveloperSettings
python $W/mission/limit.py 1200 "$BIN/UnrealEditor-Cmd.exe" $R/RTS_Survival.uproject $MAP -game -unattended -nosplash -deterministicaudio -NoLiveCoding \
  -DisablePlugins=Fab,BpGeneratorUltimate -RenderOffscreen -windowed -ForceRes -ResX=${SIZE%x*} -ResY=${SIZE#*x} \
  "-ini:Game:[$PIE]:bApplyPIEStartupOverrides=True,[$PIE]:DifficultyLevel=Normal" "-WarsawScript=$SCRIPT" "${WAY[@]}" -abslog=$L.log > $L.out 2>&1
echo "shots: exit $?"
ls $R/Saved/Warsaw/mission/shots | grep "^${NAME}_" | wc -l
