"""Loads the saved mission content of Coop_Paris in a fresh process and prints what is in it. Changes nothing.

    bash mission_cmd.sh checkcontent -run=pythonscript -script=<this file>
"""
import unreal

ROOT = "/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Paris"
A = unreal.CoopBerlinAuthoring


def log(text):
    unreal.log_warning("PARIS_CHECK " + str(text)[:900])


def defaults(path):
    kind = unreal.load_class(None, "%s.%s_C" % (path, path.rsplit("/", 1)[1]))
    return unreal.get_default_object(kind)


manager = defaults(ROOT + "/BP_CoopParisMissionManager")
missions = manager.get_editor_property("Missions")
log("stages %d" % len(missions))
for stage in missions:
    log("%s id=%s title=%s hidden=%s" % (stage.get_class().get_name() if stage else None,
                                         A.get_text(stage, "CoopId"), A.get_text(stage, "CoopTitle"),
                                         A.get_text(stage, "bCoopHidden")))
crown = defaults(ROOT + "/BP_CoopParis_Crown")
log("crown " + A.get_text(crown, "SupplyPointSettings"))
films = unreal.load_asset(ROOT + "/DataAssets/DA_CoopParis_Films")
for film in ("Opening", "TurnArc", "TurnInvalides", "TurnTower", "Break", "Victory", "DefeatSouth", "DefeatNorth"):
    text = A.get_text(films, film)
    log("film %s shots=%d voice=%d" % (film, text.count("DurationMs="), text.count("/Paris/Paris_")))
data = unreal.load_asset(ROOT + "/DataAssets/DA_CoopParis")
log("levels " + A.get_text(data, "Levels"))
log("squad " + A.get_text(data, "BurrowerSquad"))
log("done")
