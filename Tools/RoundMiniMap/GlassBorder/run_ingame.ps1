# In-game check of one glass version through the real W_BP_MiniMap (coordinator's -MiniMapControlsValidate hook).
# Usage: run_ingame.ps1 -Ver V2     -> shots copied to Docs/Concepts/RoundMiniMap/GlassBorder/_ingame/<Ver>_*.png
param([string]$Ver = "V1")
$dir = "D:/UE5Projects/RTS_Survival/Source/Tools/RoundMiniMap/GlassBorder"
$shots = "D:/UE5Projects/RTS_Survival/Saved/MiniMapControlsTest"
$dest = "D:/UE5Projects/RTS_Survival/Docs/Concepts/RoundMiniMap/GlassBorder/_ingame"
New-Item -ItemType Directory -Force $dest | Out-Null
$glass = "/Game/RTS_Survival/Blueprints/GameUI/MiniMap/RoundGlass"
$start = Get-Date
$exe = "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
$args = @('"D:/UE5Projects/RTS_Survival/RTS_Survival.uproject"', '/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall', '-game',
  '-RenderOffscreen', '-windowed', '-ResX=1600', '-ResY=900', '-ForceRes', '-unattended', '-nosplash', '-NoLoadingScreen',
  '-NoLiveCoding', '-DisablePlugins=Fab,BpGeneratorUltimate', '-MiniMapControlsValidate',
  "-MiniMapBorderMaterial=$glass/MI_MiniMapRoundBorder_$Ver", "-MiniMapGlassPaneMaterial=$glass/MI_MiniMapRoundPane_$Ver",
  "-abslog=$dir/ingame_$Ver.log")
$p = Start-Process -FilePath $exe -ArgumentList $args -PassThru -WindowStyle Hidden
if (-not $p.WaitForExit(600000)) { "TIMEOUT pid $($p.Id)"; Stop-Process -Id $p.Id -Force } else { "exit $($p.ExitCode)" }
Get-ChildItem $shots -Filter *.png | Where-Object { $_.LastWriteTime -gt $start } | ForEach-Object {
  Copy-Item $_.FullName "$dest/$($Ver)_$($_.Name)"; "copied $($_.Name)"
}
