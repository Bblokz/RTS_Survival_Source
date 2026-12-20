# Starts the background editor with the command loop (BerlinMap/berlin_cmd.py talks to it) and opens Coop_Berlin.
$b='D:\UE5Projects\RTS_Survival\Saved\Multiplayer\codex\berlin'; $ready='D:\UE5Projects\RTS_Survival\Saved\Berlin\cmd\server_ready.txt'
Remove-Item $ready -ErrorAction SilentlyContinue
$p=Start-Process -PassThru 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor.exe' -ArgumentList "`"D:\UE5Projects\RTS_Survival\RTS_Survival.uproject`" -ExecCmds=`"py D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/berlin_editor_server.py`" -unattended -nosplash -RenderOffscreen -nosound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -abslog=$b\editor.log"
$p.Id | Out-File "$b\editor.pid" -Encoding ascii
for($i=0;$i -lt 120;$i++){ if(Test-Path $ready){break}; Start-Sleep 3 }
"pid $($p.Id) ready after $($i*3)s"
