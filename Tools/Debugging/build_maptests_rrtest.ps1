# Builds RTS_SurvivalShippingMapTests Win64 Shipping (test hooks + chaos runner compiled in). Log: E:\RR_test\logs\build_maptests.log
$Build = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Build\BatchFiles\Build.bat'
& cmd /c "`"$Build`" RTS_SurvivalShippingMapTests Win64 Shipping -Project=`"D:\UE5Projects\RTS_Survival\RTS_Survival.uproject`" -WaitMutex -NoHotReload > E:\RR_test\logs\build_maptests.log 2>&1"
exit $LASTEXITCODE
