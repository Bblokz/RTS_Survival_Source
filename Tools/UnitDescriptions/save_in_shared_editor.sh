#!/bin/sh
# Fills DA_UnitDescriptions and the icon rows of DA_TacticalIconCatalog inside the shared editor (AgentEditor/ensure.ps1), so
# that editor never holds an older version. Every running game keeps both files open, so this waits for a moment without one.
# usage: save_in_shared_editor.sh [minutes to wait]
export MSYS_NO_PATHCONV=1
ROOT=D:/UE5Projects/RTS_Survival; HERE=$ROOT/Source/Tools/UnitDescriptions
A=$ROOT/Content/RTS_Survival/Blueprints/GameUI/UnitDescription/DA_UnitDescriptions.uasset
B=$ROOT/Content/RTS_Survival/Textures/GameUI/UnitIcons/Tactical/Placard/DA_TacticalIconCatalog.uasset
END=$(( $(date +%s) + ${1:-120} * 60 ))
STATUS=$(powershell -File $ROOT/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r')
while [ "$(date +%s)" -lt $END ]; do
  EDITOR_ID=$(netstat -ano | grep LISTENING | grep "127.0.0.1:30000 " | awk '{print $5}' | tr -d '\r')
  OTHERS=$(powershell -ExecutionPolicy Bypass -File $HERE/file_holders.ps1 "$(echo $A | tr / '\\')" "$(echo $B | tr / '\\')" | tr -d '\r' | sed 's/^[^:]*: *//' | tr ' ' '\n' | grep -v "^$EDITOR_ID\$" | grep -v '^$')
  if [ -z "$OTHERS" ] && [ -n "$EDITOR_ID" ]; then
    STATUS=$(powershell -File $ROOT/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r')
    [ "$STATUS" = AWAY ] || { echo "owner is $STATUS, stopped"; exit 2; }
    cd $ROOT/Source/Tools/BerlinMap/mission
    OUT=$(python ep.py 30000 $HERE/fill_unit_descriptions.py; python ep.py 30000 $HERE/fill_icon_rows.py)
    echo "$OUT" | grep -o "UNITDESC [^']*\|error.*" 
    [ "$(echo "$OUT" | grep -o 'saved=True' | wc -l)" = 2 ] && { echo SAVED; exit 0; }
    # Only a file that a game opened in between is worth another try.
    echo "$OUT" | grep -q 'saved=False' || { echo "$OUT" | tail -5; echo "not saved"; exit 1; }
  fi
  sleep 8
done
echo "not saved in time, still open in: $OTHERS"; exit 1
