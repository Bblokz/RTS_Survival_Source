#!/bin/bash
# finish_lefh.sh [tries] : gives the mesh of the leFH 18 its towing data as soon as no editor holds the file, then tests it.
# Looks every 5 minutes. Starts an editor only when the file is free and the owner's status allows changes to assets.
cd /d/UE5Projects/RTS_Survival
F='D:\UE5Projects\RTS_Survival\Content\RTS_Survival\Blueprints\Turrets\EmbeddedTurrets\LeFH_105mm\Mesh\SK_FieldHaubitze.uasset'
for i in $(seq ${1:-1}); do
  [ $i -gt 1 ] && sleep ${WAIT:-300}
  FREE=$(powershell -NoProfile -Command "try { [IO.File]::Open('$F','Open','ReadWrite','None').Close(); 'free' } catch { 'held' }" | tr -d '\r')
  STATUS=$(powershell -NoProfile -File Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r')
  echo "file $FREE, owner $STATUS"
  [ "$FREE" = free ] && [[ "$STATUS" == AWAY* || "$STATUS" == WORKING* ]] || continue
  bash Source/Tools/TowFleet/set_carriage.sh SK_FieldHaubitze | grep -q "ZZ SK_FieldHaubitze saved" || continue
  echo "saved"; bash Source/Tools/TowFleet/tow_test.sh lefh_saved 1 Tank_Sdkfz250:Squad_Ger_LefH18; exit 0
done
echo "still held"; exit 1
