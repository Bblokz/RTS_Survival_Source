#!/bin/sh
# send a python file (or -c code) to the boulevard -nullrhi editor
export NPOI_CMD=D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/boulevard/cmd
python D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/newpois/npoi_cmd.py "$@"
