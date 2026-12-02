# Test exes (chaos phase fixes, enemy trench fix) + final full-map package to E:\RR_test\Shipping_final.
function Wait-Ubt { $i=0; while ((Get-CimInstance Win32_Process -Filter "Name='dotnet.exe'" | Where-Object { $_.CommandLine -match 'UnrealBuildTool' }) -and $i -lt 120) { Start-Sleep 30; $i++ } }
$Build = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Build\BatchFiles\Build.bat'
$Proj = 'D:\UE5Projects\RTS_Survival\RTS_Survival.uproject'
Wait-Ubt
& cmd /c "`"$Build`" RTS_SurvivalShippingMapTests Win64 Shipping -Project=`"$Proj`" -WaitMutex -NoHotReload > E:\RR_test\logs\build_maptests.log 2>&1"
"MAPTESTS EXIT $LASTEXITCODE"
Wait-Ubt
& cmd /c "`"$Build`" RTS_SurvivalShippingEnemyAITests Win64 Shipping -Project=`"$Proj`" -WaitMutex -NoHotReload > E:\RR_test\logs\build_enemyai.log 2>&1"
"ENEMYAI EXIT $LASTEXITCODE"
Wait-Ubt
$env:RR_ARCHIVE='E:\RR_test\Shipping_final'
powershell -NoProfile -ExecutionPolicy Bypass -File E:\RR_test\scripts\package_shipping.ps1
"PKG EXIT $LASTEXITCODE"
