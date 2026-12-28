# basenav.sh <mask> <round> : building and base driving test without graphics
export MSYS_NO_PATHCONV=1; R=D:/UE5Projects/RTS_Survival; L=$R/Saved/SmoothDrive/logs/basenav_$1_$2.log
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" $R/RTS_Survival.uproject /Game/RTS_Survival/Maps/UnitTests/UT_Nomadics -game -unattended -nosound -nullrhi -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -VehicleBaseNavValidate "-dpcvars=RTS.SmoothDriving=$1" -abslog=$L >/dev/null 2>&1
