#!/usr/bin/env bash
# Team weapon veterancy camo rollout: imports the painted parts, re-applies the Brummbaer camo spec (carriage meshes in
# extra_marked) with the vehicle camo kit, appends the team weapon swaps to DA_VeterancyCamo, then captures every gun at
# veterancy level 3. Each step takes the shared debuggame lock through run_twcamo_editor.sh / run_twcamo_capture.sh.
set -u
T=D:/UE5Projects/RTS_Survival/Source/Tools/TeamWeaponCamo
KIT=C:/Users/basbl/AppData/Local/Temp/claude/s/477664656651/scratchpad/vetcamo
cd $T
export TWCAMO_NOWAIT=1
echo "== import $(date)"
bash run_twcamo_editor.sh import_parts.py Pak40=EisernesKreuz Pak38=EisernesKreuz LeFH=EisernesKreuz Morser=EisernesKreuz \
  Flak37_Carriage=EisernesKreuz Flak37_Gun=EisernesKreuz Mortar80_Carriage=EisernesKreuz Mortar80_Gun=EisernesKreuz
echo "== brummbaer spec $(date)"
cp $KIT/apply_list.txt $KIT/apply_list.before_tw.txt
echo "Brummbar_Yelow_Camo" > $KIT/apply_list.txt
cp $KIT/kit/ue_apply_vetcamo.py $T/_kit_apply_vetcamo.py
bash run_twcamo_editor.sh _kit_apply_vetcamo.py
rm -f $T/_kit_apply_vetcamo.py
cp $KIT/apply_list.before_tw.txt $KIT/apply_list.txt
python -c "import json;r=json.load(open('$KIT/apply_report.json'));print('apply errors',r['errors']);print(json.dumps(r['textures'],indent=1)[:900]);print('entries',r.get('data_asset_entries'))"
echo "== da swaps $(date)"
bash run_twcamo_editor.sh append_tw_swaps.py
cat D:/UE5Projects/RTS_Survival/Saved/TeamWeaponCamo/weapons/da_swaps_report.json
echo "== capture $(date)"
unset TWCAMO_NOWAIT
bash run_twcamo_capture.sh D:/UE5Projects/RTS_Survival/Saved/TeamWeaponCamo/lists/rollout.txt C:/Users/basbl/AppData/Local/Temp/claude/s/536006266001/scratchpad/twcap/rollout 2>&1 | grep -a "veterancy\|RTS_PORTRAIT done\|rror" | tail -20
echo "== done $(date)"
