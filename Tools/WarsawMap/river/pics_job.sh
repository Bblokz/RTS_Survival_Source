#!/bin/sh
# pics_job.sh [dry]   the one river picture job (pics_job.py) in a Development editor that quits by itself after at most 9 minutes.
# dry = sequence test without graphics on the small test map. Exit 75 = no slot or import window, 76 = owner status, 77 = place given away: start again.
export MSYS_NO_PATHCONV=1 PYTHONDONTWRITEBYTECODE=1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/WarsawMap; K=gpu; X="-RenderOffscreen -ResX=1600 -ResY=900"
[ "$1" = dry ] && { K=ue; X=-nullrhi; export RIVER_DRY=1; }
python $T/run_locked.py $K river --wait ${WAIT:-240} -- python $T/landmarks/gated_editor.py D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe $R/RTS_Survival.uproject \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" "-ExecCmds=py $T/river/pics_job.py" $X -unattended -nosplash -nosound -NoLiveCoding \
  -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$R/Saved/Warsaw/river/pics_$K.log > $R/Saved/Warsaw/river/pics_$K.out 2>&1
echo "exit $?"; grep run_locked $R/Saved/Warsaw/river/pics_$K.out | tail -2; cat $R/Saved/Warsaw/river/final$([ "$1" = dry ] && echo _dry)/job.txt
