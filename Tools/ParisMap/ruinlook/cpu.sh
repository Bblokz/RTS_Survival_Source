#!/bin/bash
# cpu.sh <name> <preview args>   old and new CPU picture as one sheet: pics/cpu/<name>_pair.jpg
BL=/d/Blender/BlenderSoftware/5/Blender5.0.exe; H=D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/ruinlook; O=D:/UE5Projects/RTS_Survival/Saved/Paris/ruins2/look/pics/cpu; N=$1; shift
[ -f $O/${N}_old.png ] || $BL -b --factory-startup --python $H/look_preview.py -- --old --sheet ${N}_old "$@" 2>&1 | grep -E "Error|line" &
$BL -b --factory-startup --python $H/look_preview.py -- --sheet ${N}_new "$@" 2>&1 | grep -E "Error|line"; wait
python -c "
from PIL import Image
a,b=[Image.open('$O/$N'+s+'.png').convert('RGB') for s in ('_old','_new')]
c=Image.new('RGB',(1600,1800)); c.paste(a,(0,0)); c.paste(b,(0,900)); c.save('$O/${N}_pair.jpg',quality=90)"
