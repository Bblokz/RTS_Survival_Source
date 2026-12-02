# Expansions die with their nomadic owner: plain Shipping re-stage (no cook), MapTests exe, editor compile check.
function Wait-Ubt { $i=0; while ((Get-CimInstance Win32_Process -Filter "Name='dotnet.exe'" | Where-Object { $_.CommandLine -match 'UnrealBuildTool' }) -and $i -lt 120) { Start-Sleep 30; $i++ } }
$Build = 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Build\BatchFiles\Build.bat'
Wait-Ubt
$env:RR_ARCHIVE='E:\RR_test\Shipping_final'
powershell -NoProfile -ExecutionPolicy Bypass -File E:\RR_test\scripts\package_shipping.ps1 -SkipCook
"PKG EXIT $LASTEXITCODE"
Wait-Ubt
powershell -NoProfile -ExecutionPolicy Bypass -File E:\RR_test\scripts\build_maptests.ps1
"MAPTESTS EXIT $LASTEXITCODE"
Wait-Ubt
& cmd /c "`"$Build`" RTS_SurvivalEditor Win64 Development -Project=`"D:\UE5Projects\RTS_Survival\RTS_Survival.uproject`" -WaitMutex -NoHotReload > E:\RR_test\logs\build_editor.log 2>&1"
"EDITOR EXIT $LASTEXITCODE"
