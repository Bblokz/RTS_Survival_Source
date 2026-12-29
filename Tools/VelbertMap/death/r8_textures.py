"""Round 8: the repaired hard and story textures (dth_paint.py, dth_paint_sites.py with DTH_TEX=textures/r8/).
    DTH_TRIAL=Trial8 sh run_assets.sh <this file> r8_tex      new textures and two instances in the trial folder
    sh run_assets.sh <this file> r8_tex_live                  the six live textures; live_guard.py lets it through only in main's window"""
import os
import sys
import traceback

os.environ["DTH_STEPS"] = "none"
sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/death"]
import unreal  # noqa: E402
import build_assets as ba  # noqa: E402

KINDS = {"BC": ("BaseColor", True, "TC_DEFAULT", "TEXTUREGROUP_WORLD"), "N": ("Normal", False, "TC_NORMALMAP", "TEXTUREGROUP_WORLD_NORMAL_MAP"), "ORM": ("ORM", False, "TC_MASKS", "TEXTUREGROUP_WORLD")}


def run():
    for name in ("Hard", "Story"):
        for kind, (_, srgb, compression, group) in KINDS.items():
            asset = "T_VEL_DTH_%s_%s" % (name, kind)
            t = ba.bring(ba.SRC + "textures/r8/%s.png" % asset, ba.TEX, asset)
            want = dict(srgb=srgb, compression_settings=getattr(unreal.TextureCompressionSettings, compression), lod_group=getattr(unreal.TextureGroup, group))
            for k, v in want.items():
                t.set_editor_property(k, v)
            ba.save(ba.TEX + "/" + asset)
            ba.check(all(t.get_editor_property(k) == v for k, v in want.items()), asset + " settings")
            ba.say("texture %s/%s %d x %d" % (ba.TEX, asset, t.blueprint_get_size_x(), t.blueprint_get_size_y()))
        if ba.HOME != ba.LIVE:
            ba.instance(name, ba.PBR, {KINDS[k][0]: "%s_%s" % (name, k) for k in KINDS})


try:
    run()
except Exception:
    ba.fails.append(traceback.format_exc())
ba.say("R8 DONE fails=%d %s" % (len(ba.fails), ba.fails))
