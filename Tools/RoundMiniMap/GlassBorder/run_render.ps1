param([string]$Only = "", [string]$UseSpec = "")
$dir = "D:/UE5Projects/RTS_Survival/Source/Tools/RoundMiniMap/GlassBorder"
Remove-Item "$dir/render_out.txt" -ErrorAction SilentlyContinue
$env:RG_ONLY = $Only
$env:RG_USE_SPEC = $UseSpec
$exe = "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe"
$p = Start-Process -FilePath $exe -ArgumentList @('D:/UE5Projects/RTS_Survival/RTS_Survival.uproject','/Engine/Maps/Entry',"-ExecCmds=`"py $dir/render_previews.py`"",'-RenderOffscreen','-unattended','-nosplash','-NoLiveCoding','-DisablePlugins=Fab,BpGeneratorUltimate',"-abslog=$dir/render.log") -PassThru -WindowStyle Hidden
"pid $($p.Id)"
if (-not $p.WaitForExit(900000)) { "TIMEOUT pid $($p.Id)"; Stop-Process -Id $p.Id -Force } else { "exit $($p.ExitCode)" }
Get-Content "$dir/render_out.txt" | Where-Object { $_ -notmatch "wrote" } | Select-Object -Last 4
