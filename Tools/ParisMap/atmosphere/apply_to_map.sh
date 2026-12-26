#!/bin/bash
# apply_to_map.sh            puts the fires and the smoke on Coop_Paris: backup, place, build the navmesh, save, load again fresh and count.  5 to 10 minutes.
# apply_to_map.sh rehearse   the same on a private copy (TMP_ParisAtmoTry), which is deleted afterwards.
# Stops before saving, and names every one, when a house that carries a fire or a smoke is missing or stands more than 30 cm beside its plan (atmo_spots.json).
# Can be repeated: it replaces only its own actors and tags.  Needed again after every terrain build that makes the houses new.  Last line: PASS or FAIL.
export MSYS_NO_PATHCONV=1 PARIS_CHANNEL=paris-atmosphere PARIS_NULL=1 ATMO_TARGET=Coop_Paris
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/ParisMap; C=$R/Saved/Paris/cmd/$PARIS_CHANNEL; L=$R/Saved/Paris/atmo/logs; M=$R/Content/RTS_Survival/Maps/COOP
BIN="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64"; mkdir -p "$C" $L
fail() { echo "FAIL: $1"; [ "$ATMO_TARGET" != Coop_Paris ] && rm -f $M/$ATMO_TARGET.umap; exit 1; }
KIND=map; if [ "$1" = rehearse ]; then KIND=ue; ATMO_TARGET=TMP_ParisAtmoTry; cp $M/Coop_Paris.umap $M/$ATMO_TARGET.umap || exit 1
else
  S=$(powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r'); echo "owner: $S"
  case "$S" in AWAY|WORKING) ;; *) fail "the owner is $S, the map is left alone";; esac
fi
python -c "open('$M/$ATMO_TARGET.umap','r+b').close()" 2>/dev/null || fail "$ATMO_TARGET.umap is held by another program, it cannot be saved"
rm -f "$C"/req_*.py "$C"/res_*.txt "$C"/tmp_* "$C/server_ready.txt"
export PARIS_BOOT=$C/boot_place.py; { echo 'ATMO_STEP = "place"'; echo "exec(open('$T/atmosphere/atmo_apply.py').read())"; } > $PARIS_BOOT
# the Development editor: the DebugGame one can miss classes that are on the map
python $T/run_locked.py $KIND paris-atmosphere --wait 240 -- "$BIN/UnrealEditor.exe" $R/RTS_Survival.uproject "-ExecCmds=py $T/terrain/paris_boot.py" \
  "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" \
  -unattended -nosound -nosplash -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -nullrhi -abslog=$L/apply.log > $L/apply.lock.txt 2>&1 &
LOCK=$!
while [ ! -f "$C/res_00boot.txt" ]; do kill -0 $LOCK 2>/dev/null || { tail -5 $L/apply.lock.txt; fail "the editor ended before the placement was done"; }; sleep 3; done
grep -v "^PARIS_MAP" "$C/res_00boot.txt" | cut -c1-900; OK=0; STOP=$(grep -o "PARATMO STOP: .*" "$C/res_00boot.txt" | awk '!s[$0]++')
if tail -1 "$C/res_00boot.txt" | grep -q "^OK"; then
  python $T/paris_cmd.py -c "ATMO_STEP = 'save'
exec(open('$T/atmosphere/atmo_apply.py').read())" --timeout 1500 | tee $L/apply_save.txt; tail -1 $L/apply_save.txt | grep -q "^OK" && OK=1
fi
rm -f "$C/res_00boot.txt" $PARIS_BOOT
python $T/paris_cmd.py -c "unreal.SystemLibrary.quit_editor()" --timeout 60 > /dev/null
wait $LOCK; echo "editor closed, exit $?"          # never by force
[ -n "$STOP" ] && { echo "STOPPED BEFORE SAVING, the map file is unchanged:"; echo "$STOP"; fail "the houses do not fit the plan"; }
[ $OK = 1 ] || fail "not saved, see $L/apply.log"
echo "navmesh tiles (saved map, then the newest backup):"
B=$R/Saved/Paris/map_backups; [ "$1" = rehearse ] && B=$R/Saved/Paris/atmo/rehearsal_backups
python $T/terrain/umap_tiles.py $M/$ATMO_TARGET.umap $B/$(ls -t $B | head -1)
ATMO_STEP=check python $T/run_locked.py ue paris-atmosphere --wait 240 -- "$BIN/UnrealEditor-Cmd.exe" $R/RTS_Survival.uproject -run=pythonscript -script="$T/atmosphere/atmo_apply.py" \
  -unattended -nosound -nosplash -nullrhi -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$L/apply_check.log > $L/apply_check.txt 2>&1
[ "$1" = rehearse ] && rm -rf $M/$ATMO_TARGET.umap $R/Saved/Paris/atmo/rehearsal_backups
grep -o "PARATMO APPLY.*" $L/apply_check.log | awk '!s[$0]++' | cut -c1-900; grep -q "PARATMO APPLY PASS" $L/apply_check.log && echo PASS || { echo "FAIL: the fresh load does not match, see $L/apply_check.log"; exit 1; }
