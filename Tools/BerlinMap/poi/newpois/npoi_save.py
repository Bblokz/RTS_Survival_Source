"""Save Ger_Berlin from the -nullrhi POI editor, refusing if the file on disk changed since it was loaded."""
import os
import unreal
MAP = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Maps/GerMissions/Ger_Berlin.umap"
EXPECT = globals().get("NPOI_EXPECT_MTIME")
m = os.path.getmtime(MAP)
if EXPECT is not None and abs(m - EXPECT) > 1:
    raise RuntimeError("Ger_Berlin.umap changed on disk since load (%s vs %s): reload first" % (m, EXPECT))
world = unreal.EditorLevelLibrary.get_editor_world()
ok = unreal.EditorLoadingAndSavingUtils.save_packages([world.get_outermost()], False)
m2 = os.path.getmtime(MAP)
NPOI_EXPECT_MTIME = m2
globals()["NPOI_EXPECT_MTIME"] = m2
print("save", ok, "size", os.path.getsize(MAP), "mtime", m, "->", m2)
