# Code-only fixes: rebuild plain Shipping + re-stage (no cook) to Shipping_v4, then the MapTests exe.
function Wait-Ubt { $i=0; while ((Get-CimInstance Win32_Process -Filter "Name='dotnet.exe'" | Where-Object { $_.CommandLine -match 'UnrealBuildTool' }) -and $i -lt 120) { Start-Sleep 30; $i++ } }
Wait-Ubt
$env:RR_ARCHIVE='E:\RR_test\Shipping_v4'
powershell -NoProfile -ExecutionPolicy Bypass -File E:\RR_test\scripts\package_shipping.ps1 -SkipCook
"PKG EXIT $LASTEXITCODE"
Wait-Ubt
$Build = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Build\BatchFiles\Build.bat'
& cmd /c "`"$Build`" RTS_SurvivalShippingMapTests Win64 Shipping -Project=`"D:\UE5Projects\RTS_Survival\RTS_Survival.uproject`" -WaitMutex -NoHotReload > E:\RR_test\logs\build_maptests.log 2>&1"
"MAPTESTS EXIT $LASTEXITCODE"
