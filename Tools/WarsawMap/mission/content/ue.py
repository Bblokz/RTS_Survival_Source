"""What the Unreal scripts of this folder share: assets made once and then only filled, values as import text, one list of problems.

Only assets listed in OWN are ever saved, whatever else a script may have touched.
"""
import unreal

import plan

EAL = unreal.EditorAssetLibrary
TEXT = unreal.CoopBerlinAuthoring
DATA, STAGES = plan.DATA, plan.STAGES
OWN = {DATA + n for n in ("DA_Warschau_Tuning", "DA_Warschau_Layout", "DA_Warschau_Forces", "DA_Warschau_Checkpoints", "DA_Warschau_Cues",
                          "DA_Warschau_Films", "DA_Warschau_Convoy")}
OWN |= {STAGES + n for n in ("BP_WarsawDirector", "BP_WAR_GrainTruckMaster", "BP_WAR_GrainTruck")}
OWN |= {row["asset"] for row in plan.stages()}
PROBLEMS = []


def log(text):
    unreal.log_warning("WARSAW_CONTENT " + str(text))


def problem(text):
    PROBLEMS.append(str(text))
    log("PROBLEM " + str(text))


def ref(package):
    """/Game/A/B -> /Game/A/B.B"""
    return package + "." + package.rsplit("/", 1)[1]


def data_asset(name, native):
    path = DATA + name
    if EAL.does_asset_exist(path):
        asset = unreal.load_asset(path)
        if not isinstance(asset, native):
            raise RuntimeError("%s is no %s" % (path, native.__name__))
        return asset
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", native)
    asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, DATA.rstrip("/"), native, factory)
    if asset is None:
        raise RuntimeError("could not make " + path)
    log("new " + path)
    return asset


def blueprint(path, native):
    """@return The generated class of our Blueprint at this path; made when it is missing."""
    made = TEXT.make_blueprint(path, native.static_class())
    if made is None:
        raise RuntimeError("could not make or load " + path)
    return made


def put(target, path, text):
    """Writes one property; a refused value is a problem, not an exception, so one run shows them all."""
    answer = TEXT.set_text(target, path, text)
    if answer:
        problem("%s.%s: %s" % (target.get_name(), path, answer))


def save(path):
    if path not in OWN:
        raise RuntimeError(path + " is not ours to save")
    if not EAL.save_asset(path, only_if_is_dirty=False):
        problem("not saved: " + path)


def finish(what):
    log("%s %s, %d problems" % (what, "FAILED" if PROBLEMS else "ok", len(PROBLEMS)))
    return not PROBLEMS
