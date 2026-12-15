#!/usr/bin/env bash
# Waits for Saved/AgentLocks/debuggame_build.lockdir, any DebugGame editor and dotnet to be gone, takes the lock and
# builds RTS_SurvivalEditor Win64 DebugGame. Keeps the lock when KEEP_LOCK=1 (for a run right after the build).
set -u
LOCKS="/d/UE5Projects/RTS_Survival/Saved/AgentLocks"
LOG="D:/UE5Projects/RTS_Survival/Saved/FieldKits/Sperber/build.log"
mkdir -p /d/UE5Projects/RTS_Survival/Saved/FieldKits/Sperber
while true; do
  until mkdir "$LOCKS/debuggame_build.lockdir" 2>/dev/null; do sleep 15; done
  echo "sperber-night-sight build $(date)" > "$LOCKS/debuggame_build.lockdir/owner.txt"
  if tasklist 2>/dev/null | grep -qiE "UnrealEditor-Win64-DebugGame|dotnet.exe"; then
    rm -rf "$LOCKS/debuggame_build.lockdir"
    sleep 20
    continue
  fi
  break
done
echo "LOCK taken $(date)"
powershell -NoProfile -Command "& 'D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Build\BatchFiles\Build.bat' RTS_SurvivalEditor Win64 DebugGame '-Project=D:\UE5Projects\RTS_Survival\RTS_Survival.uproject' -WaitMutex *> '$LOG'; exit \$LASTEXITCODE"
echo "build exit=$?"
[ "${KEEP_LOCK:-0}" = 1 ] || rm -rf "$LOCKS/debuggame_build.lockdir"
grep -E "error C|error :|: error|LNK2|Total execution|UnrealEditor-RTS_Survival-Win64-DebugGame.dll" "$LOG" | grep -v "LNK1104" | head -30
ls -la --time-style=+%H:%M "D:/UE5Projects/RTS_Survival/Binaries/Win64/UnrealEditor-RTS_Survival-Win64-DebugGame.dll"
