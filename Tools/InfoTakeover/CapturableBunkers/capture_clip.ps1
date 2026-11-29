# Films the clip of the Capturable Bunkers field manual: -CapturableBunkerClip on RTS_ToCopySmall
# (GameUI/InfoTakeover/Tests/CapturableBunkerClipCapture.cpp). A player squad is ordered onto the abandoned Flak 88
# bunker; one screenshot with the UI per frame at a fixed 24 fps lands in Saved/InfoTakeover/CapturableBunkers/Frames;
# CB_CLIP lines in the log give the frame of every event. Extra switches (camera, offsets, -CBMaxFrames=30 for a quick
# framing check) go in -Extra. Check nvidia-smi first; never run it in the shared editor. DebugGame build.
param([int]$TimeoutMinutes = 15, [string]$Extra = "")
$Project = "D:\UE5Projects\RTS_Survival"
$OutDir = "$Project\Saved\InfoTakeover\CapturableBunkers"
Remove-Item -Recurse -Force "$OutDir\Frames" -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force "$OutDir\Frames" | Out-Null
$Log = "$OutDir\clip.log"
$Engine = "D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe"
$Arguments = @("$Project\RTS_Survival.uproject", "/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall",
    "-game", "-RenderOffscreen", "-unattended", "-windowed", "-ResX=1280", "-ResY=720", "-nosound", "-benchmark", "-fps=24",
    "-DisablePlugins=Fab", "-NoLiveCoding", "-CapturableBunkerClip", "-CapturableBunkerAt=0,0",
    # 4 men: exactly what the bunker needs, so the whole squad enters.
    "-CBSquad=/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/JagerTrupp/Squad_Ger_JagerTrupp.Squad_Ger_JagerTrupp_C",
    "-abslog=$Log") + ($Extra -split ' ' | Where-Object { $_ })
$Process = Start-Process -FilePath $Engine -ArgumentList $Arguments -PassThru
if (-not $Process.WaitForExit($TimeoutMinutes * 60000))
{
    "TIMEOUT: still running after $TimeoutMinutes minutes (pid $($Process.Id)); not killed, check the log"
}
"LOG $Log"
Select-String -Path $Log -Pattern "CB_CLIP" | ForEach-Object { $_.Line }
"frames: " + (Get-ChildItem "$OutDir\Frames" -Filter *.png).Count
