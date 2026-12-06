# Throwaway DebugGame editor on RTS_ToCopySmall (never the shared editor). usage: sh run_pass_through_test.sh <run> [timeout_s]
export MSYS_NO_PATHCONV=1
export PASS_RUN="$1"
OUTDIR=D:/UE5Projects/RTS_Survival/Saved/WallChunks/PassThrough/$1
mkdir -p $OUTDIR
LOG=$OUTDIR/editor.log
LIMIT="${2:-600}"
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" -ini:EditorPerProjectUserSettings:[/Script/UnrealEd.EditorLoadingSavingSettings]:bAutoSaveEnable=False -ExecCmds="py D:/UE5Projects/RTS_Survival/Source/Tools/WallChunks/PassThrough/pass_through_test.py" -LogCmds="LogWallHoleDamage Verbose, LogProjectileWallPass Verbose" -ResX=1280 -ResY=720 -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -RenderOffscreen -abslog=$LOG &
PID=$!
WAITED=0
while kill -0 $PID 2>/dev/null; do
  sleep 5; WAITED=$((WAITED+5))
  if [ $WAITED -ge $LIMIT ]; then echo "timeout, killing own editor"; taskkill //F //PID $(ps -p $PID -o winpid= 2>/dev/null) 2>/dev/null; kill $PID; break; fi
done
echo "exit after ${WAITED}s"
grep -E "PASSTEST|RTS_WALL_PASS|Error: |Ensure|LogPython: Error" $LOG | cut -c1-600 | tail -90
