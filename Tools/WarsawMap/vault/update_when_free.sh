#!/bin/sh
# update_when_free.sh "<asset paths below Vault/, without .uasset>" <vault_update.py arguments>: waits until no other editor holds these files
R=D:/UE5Projects/RTS_Survival; V=$R/Content/RTS_Survival/Blueprints/Environment/Warsaw/Vault; F=""
for a in $1; do F="$F $V/$a.uasset"; done
shift; n=0
while [ $n -lt 360 ]; do
  if E:/Python11/python.exe -c "import sys
for p in sys.argv[1:]: open(p,'r+b').close()" $F 2>/dev/null; then
    sh $R/Source/Tools/WarsawMap/vault/cmdlet_dev.sh vault_update.py vault_update "$@" > $R/Saved/Warsaw/vault/update.out 2>&1
    grep -a "VAULTB\|LogPython: Error" $R/Saved/Warsaw/vault/vault_update.log | sed 's/.*LogPython: //' | cut -c1-330
    grep -aq "UPDATE DONE" $R/Saved/Warsaw/vault/vault_update.log && { echo "saved $(date +%T)"; exit 0; }
    tail -1 $R/Saved/Warsaw/vault/update.out; echo "not saved $(date +%T)"
  fi
  sleep 20; n=$((n+1))
done
echo "still held after two hours"; exit 1
