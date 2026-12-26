"""Adds Coop_Paris to ExcludedMaps of the Ambient Effects settings (no dust devils there) in Config/DefaultGame.ini; touches nothing else.   python dust_off.py [file]
FRTSMapInventory's start-up list (RTSStartupAssets.cpp, Gather) leaves map references out, so the entry loads no map."""
import sys

FILE = sys.argv[1] if len(sys.argv) > 1 else "D:/UE5Projects/RTS_Survival/Config/DefaultGame.ini"
HEAD, LINE = b"[/Script/RTS_Survival.RTSAmbientFxSettings]", b"+ExcludedMaps=/Game/RTS_Survival/Maps/COOP/Coop_Paris.Coop_Paris"
old = open(FILE, "rb").read()
assert old[:2] not in (b"\xff\xfe", b"\xfe\xff"), "UTF-16 file"
end = b"\r\n" if old.count(b"\r\n") * 2 > old.count(b"\n") else b"\n"
if LINE in old:
    print("already there")
elif HEAD in old:
    at = old.index(b"\n", old.index(HEAD)) + 1 if b"\n" in old[old.index(HEAD):] else None
    assert at, "the section head is the last line without an end"
    new = old[:at] + LINE + end + old[at:]
else:
    new = old + (b"" if old.endswith(b"\n") else end) + end + HEAD + end + LINE + end
if LINE not in old:
    assert open(FILE, "rb").read() == old, "somebody wrote the file in the meantime: run again"
    open(FILE, "wb").write(new)
    assert open(FILE, "rb").read() == new
    print("added", len(new) - len(old), "bytes")
