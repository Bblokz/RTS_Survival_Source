"""check_dll.py [dbg]: is the game library there, whole, and does it hold today's code of the mission? A failed link of any session deletes it.
Call it inside the slot: a build waits for every slot of its configuration, so the library cannot change after this until the game has ended."""
import sys

BIN = "D:/UE5Projects/RTS_Survival/Binaries/Win64/UnrealEditor-RTS_Survival%s.dll"
# The newest texts of our code; change them with the code.
WORDS = ("column_sees unit=", "strip shown=", "Seen by the column")

path = BIN % ("-Win64-DebugGame" if "dbg" in sys.argv[1:] else "")
try:
    with open(path, "rb") as library:
        content = library.read()
except OSError as problem:
    print("check_dll: no library: %s" % problem)
    sys.exit(1)
missing = [word for word in WORDS if word.encode("utf-16-le") not in content]
print("check_dll: %s" % ("old code, without %s" % missing if missing else "ok"))
sys.exit(1 if missing else 0)
