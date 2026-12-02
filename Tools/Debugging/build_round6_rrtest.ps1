# Nomadic deploy-callback guard: rebuild plain Shipping + re-stage Shipping_final (no cook), then MapTests exe.
function Wait-Ubt { $i=0; while ((Get-CimInstance Win32_Process -Filter "Name='dotnet.exe'" | Where-Object { $_.CommandLine -match 'UnrealBuildTool' }) -and $i -lt 120) { Start-Sleep 30; $i++ } }
Wait-Ubt
$env:RR_ARCHIVE='E:\RR_test\Shipping_final'
powershell -NoProfile -ExecutionPolicy Bypass -File E:\RR_test\scripts\package_shipping.ps1 -SkipCook
"PKG EXIT $LASTEXITCODE"
Wait-Ubt
powershell -NoProfile -ExecutionPolicy Bypass -File E:\RR_test\scripts\build_maptests.ps1
"MAPTESTS EXIT $LASTEXITCODE"
