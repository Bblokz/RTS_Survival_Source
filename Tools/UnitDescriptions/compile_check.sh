#!/bin/sh
# Compiles only the files of the unit description panel and the three widgets that show it, without linking; the game DLL
# stays as it is.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
S=$R/Source/RTS_Survival
LOG=$R/Saved/UnitDescriptions/logs/single.log
python $R/Source/Tools/WarsawMap/shared_build.py yield 10
set --
for f in $S/GameUI/UnitDescription/*.cpp $S/GameUI/UnitDescription/Tests/*.cpp \
  $S/GameUI/TrainingUI/TrainingDescription/W_TrainingDescription.cpp \
  $S/GameUI/BuildingExpansion/BxpDescriptionWidget/W_BxpDescription.cpp \
  $S/GameUI/ActionUI/SelectedUnitInfo/W_SelectedUnitInfo.cpp \
  $S/GameUI/ActionUI/SelectedUnitInfo/UnitDescriptionItem/W_SelectedUnitDescription.cpp; do
  set -- "$@" "-SingleFile=$f"
done
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Build/BatchFiles/Build.bat" RTS_SurvivalEditor Win64 Development \
  -Project=$R/RTS_Survival.uproject -NoEngineChanges -WaitMutex "$@" > $LOG 2>&1
echo "compile rc=$?"
awk '/^\[[0-9]+\//{f=$NF} /error [A-Z]+[0-9]+|Error:/{print f" <- "$0}' $LOG | sed 's#D:.UE5Projects.RTS_Survival.Source.RTS_Survival.##' | cut -c1-240 | sort -u | head -40
