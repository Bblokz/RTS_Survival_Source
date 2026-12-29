"""Colour of the blown paper and the ash flakes in our Paris copy of the street litter. Berlin's system and the shared material are only read.

    LIV2_LITTER=set  bash run_headless.sh <this file> litter_set      changes and saves NS_PAR_LIV2_StreetLitter
    LIV2_LITTER=read bash run_headless.sh <this file> litter_read     reads it back in a fresh editor, changes nothing

fogproof_build.py calls colour() too, so a rebuild of the copy keeps these colours.
The engine draws red, green and blue of a sheet separately between low and high (NiagaraStatelessModule_InitializeParticle.ush): a wide range gives pink
and green sheets, so the ranges are narrow. The sheet texture is almost white, so these numbers are the colour of the paper."""
import os
import re
import traceback
import unreal
PARIS = "/Game/RTS_Survival/Blueprints/Environment/Paris/Living2/NS_PAR_LIV2_StreetLitter"
BERLIN = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Ambient/Litter/NS_BerlinStreetLitter_B"
MATERIALS = {"Paper": "M_BerlinAmbient_Litter", "Ash": "M_BerlinAmbient_Litter"}
COLOURS = {"Paper": ((0.22, 0.19, 0.14), (0.28, 0.245, 0.185)),      # Berlin (0.62, 0.60, 0.55) to (0.95, 0.93, 0.86)
           "Ash": ((0.12, 0.112, 0.10), (0.22, 0.205, 0.185))}       # Berlin (0.10, 0.10, 0.10) to (0.75, 0.74, 0.72)
CLASS = "NiagaraStatelessModule_InitializeParticle"


def log(*a): unreal.log("PARLIV2 " + " ".join(str(x) for x in a))


def light(c): return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]


def layers(path):
    """{emitter name: (its InitializeParticle module, its materials)} of the lightweight emitters of one system."""
    unreal.load_asset(path); inside = [o for o in unreal.ObjectIterator(unreal.Object) if o is not None and unreal.SystemLibrary.get_path_name(o).startswith(path + ".")]; out = {}
    for o in inside:
        if o.get_class().get_name() != CLASS: continue
        home = o.get_outer(); mats = [r.get_editor_property("material") for r in inside if isinstance(r, unreal.NiagaraSpriteRendererProperties) and r.get_outer() == home]
        out[re.sub(r"_\d+$", "", home.get_name())] = (o, [m.get_name() if m else None for m in mats])
    return out


def ends(module):
    d = module.get_editor_property("ColorDistribution"); lo, hi = d.get_editor_property("Min"), d.get_editor_property("Max")
    return tuple(round(getattr(lo, k), 4) for k in "rgb"), tuple(round(getattr(hi, k), 4) for k in "rgb"), d.export_text()


def show(path):
    found = {}
    for name, (module, mats) in layers(path).items():
        lo, hi, text = ends(module); found[name] = (lo, hi, mats, text); log("  layer", name, "low", lo, "high", hi, "mean light %.3f" % ((light(lo) + light(hi)) / 2), mats, text)
    return found


def colour(path=PARIS):
    if not path.startswith("/Game/RTS_Survival/Blueprints/Environment/Paris/Living2/"): raise RuntimeError("not our asset: " + path)
    mine = layers(path)
    for name, (lo, hi) in COLOURS.items():
        module = mine[name][0]; d = module.get_editor_property("ColorDistribution"); rgba = lambda c: "(R=%g,G=%g,B=%g,A=1)" % c
        d.import_text("(Mode=NonUniformRange,ChannelConstantsAndRanges=(%s),Min=%s,Max=%s)" % (",".join("%g" % v for v in lo + (1,) + hi + (1,)), rgba(lo), rgba(hi)))
        module.modify(); module.set_editor_property("ColorDistribution", d)


def check(found, wanted):
    bad = 0
    for name, (lo, hi) in wanted.items():
        f = found.get(name); ok = f and all(abs(a - b) < 0.001 for a, b in zip(f[0] + f[1], lo + hi)) and f[2] == [MATERIALS[name]] and "NonUniformRange" in f[3]
        if not ok: bad += 1; log("ERROR wrong", name, f)
    return bad


def main(change):
    berlin = show(BERLIN); log("Paris before:"); before = show(PARIS); bad = 0
    if change:
        colour(); log("Paris after:"); after = show(PARIS); bad += check(after, COLOURS)
        for name in before:
            if name not in COLOURS and before[name] != after[name]: bad += 1; log("ERROR changed too", name)
        if show(BERLIN) != berlin: bad += 1; log("ERROR Berlin changed")
        if bad: log("NOT SAVED")
        elif os.path.isfile("D:/UE5Projects/RTS_Survival/Saved/Paris/locks/build.owner"): bad += 1; log("ERROR a build runs, NOT SAVED")
        elif not unreal.EditorAssetLibrary.save_asset(PARIS, False): bad += 1; log("ERROR file held, NOT SAVED")
        else: log("SAVED")
    else:
        bad += check(before, COLOURS)
        try: log("  switched on:", re.findall(r'bIsEnabled=(\w+).{0,400}?Name="(\w+)"', unreal.load_asset(PARIS).get_editor_property("EmitterHandles").__str__()) or str(unreal.load_asset(PARIS).get_editor_property("EmitterHandles"))[:1500])
        except Exception as e: log("  switches cannot be read:", e)      # noqa: BLE001
    log("DONE errors:", bad)


if __name__ == "__main__":
    try: main(os.environ.get("LIV2_LITTER") == "set")
    except Exception: log("ERROR", traceback.format_exc())      # noqa: BLE001
