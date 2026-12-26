#!/bin/sh
# import_last.sh: the last vault import in one go (heap glow, burnt silo, fixed smoke hue), for the common import window. Does not repeat itself.
R=D:/UE5Projects/RTS_Survival; L=$R/Saved/Warsaw/vault/vault_update.log
sh $R/Source/Tools/WarsawMap/vault/cmdlet_dev.sh vault_update.py vault_update materials effects > $R/Saved/Warsaw/vault/update.out 2>&1
tail -1 $R/Saved/Warsaw/vault/update.out
grep -a "UPDATE DONE\|Error saving\|LogPython: Error\|LogMaterial: Error" $L | cut -c1-250
date +%T
