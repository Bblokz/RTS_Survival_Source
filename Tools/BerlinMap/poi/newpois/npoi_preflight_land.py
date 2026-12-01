"""Pre-flight (2026-12-01): prove landscape region export -> identical import (heights + 6 layers) under -nullrhi."""
import math
import struct
import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/land/"
sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
land = [a for a in sub.get_all_level_actors() if isinstance(a, unreal.LandscapeProxy)][0]
info = unreal.RTSShortsLandscapeLibrary.get_landscape_grid_info(land)
print("grid info:", info)
ltf = land.get_actor_transform()
inv = ltf.inverse()
p = inv.transform_location(unreal.Vector(-2200, -20000, 0))
i0, j0 = int(p.x) - 5, int(p.y) - 5
i1, j1 = i0 + 10, j0 + 10
tl = land.get_editor_property("target_layers")
names = [str(k) for k in tl.keys()]
infos = [tl[k].get_editor_property("layer_info_obj") for k in tl.keys()]
print("layers:", names)
hf = OUT + "pf_height.r16"
lfs = [OUT + "pf_%s.r8" % n for n in names]
ok = unreal.RTSShortsLandscapeLibrary.export_landscape_region(land, i0, j0, i1, j1, hf, infos, lfs)
print("export", ok, os.path.getsize(hf) if (os := __import__("os")).path.exists(hf) else None)
h = struct.unpack("<%dH" % (11 * 11), open(hf, "rb").read())
print("height sample", h[:5])
ok2 = unreal.RTSShortsLandscapeLibrary.import_landscape_region(land, i0, j0, i1, j1, hf, infos, lfs)
print("import identical", ok2)
ok3 = unreal.RTSShortsLandscapeLibrary.export_landscape_region(land, i0, j0, i1, j1, OUT + "pf_height2.r16", [], [])
print("re-export equal:", open(hf, "rb").read() == open(OUT + "pf_height2.r16", "rb").read())
