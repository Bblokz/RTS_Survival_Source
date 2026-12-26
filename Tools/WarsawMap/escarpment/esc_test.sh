#!/bin/bash
# esc_test.sh: esc_test.py in a throwaway editor without graphics (Development; ESC_DBG=1: DebugGame). The map is loaded, never saved.
export MSYS_NO_PATHCONV=1 WARSAW_CHANNEL=escarpment WARSAW_NOSAVE=1
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/WarsawMap; C=$R/Saved/Warsaw/cmd/escarpment; O=$R/Saved/Warsaw/escarpment
export WARSAW_BOOT=$T/escarpment/esc_test.py
DBG=""; EXE=UnrealEditor.exe; [ -n "$ESC_DBG" ] && { DBG=--debuggame; EXE=UnrealEditor-Win64-DebugGame.exe; }
while [ -f $O/hold_test ]; do sleep 5; done        # an import of the package is not complete yet
mkdir -p "$C" $O/test; rm -f "$C"/req_*.py "$C"/res_*.txt
python $T/run_locked.py ue escarpment --wait 180 $DBG -- D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE \
  $R/RTS_Survival.uproject "-ExecCmds=py $T/terrain/warsaw_boot.py" "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" \
  -unattended -nosplash -nosound -nullrhi -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$O/test.log > $O/test_lock.log 2>&1 &
LOCK=$!
while [ ! -f "$C/res_00boot.txt" ] && kill -0 $LOCK 2>/dev/null; do sleep 3; done
cat "$C/res_00boot.txt" 2>/dev/null || { echo "no result"; tail -3 $O/test_lock.log; }
python $T/warsaw_cmd.py -c "unreal.SystemLibrary.quit_editor()" --timeout 60 > /dev/null
wait $LOCK; echo "editor closed, exit $?"
