"""Check Berlin authoring data and exact UE property text before importing.

Pass --loaded with a JSON array of resolved object/class paths from the editor
to check soft loads, and --instances with a JSON array of {id,parent,package,
managerOwned} for the placed stages. Without these the checks are preflight only.
"""
import argparse
import json
import math
from pathlib import Path

HERE = Path(__file__).parent
ROOT = "/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin/"
STAGES = ("Arrival KeepHQ Patrols StayUndetected StopRunners ReachLeitturm HoldRelay "
          "ResponseForce Counterattack RailYard RaidReichstag ForgeStation CellarPeople "
          "DemeterPod Ju52Crash FieldHospital").split()
CUES = ("Flee Stopped Approach Transfer Secured Siren Alarm RelayAlarm SabotageDelay "
        "TrainRelief Sabotaged Raided CrewCalm CrewEngaged CrewLost Sighted Intel "
        "ForgeDrop Cellar Demeter Crash Hospital PingCellar PingCrash PingHospital Supply").split()
PARENTS = {2: "CoopKeepHQ", 4: "CoopStayUndetected", 9: "CoopCounterattack", 12: "CoopForgeStation"}
CUTS = ("Opening", "Reichstag", "Sturmovik")
PARTS = {"Opening": ("Intro", "Live", "Tour", "Return"), "Reichstag": ("Tour", "Return"), "Sturmovik": ("Runway",)}
TEXT_FIELDS = {"Title", "Subtitle", "Location", "LocationSubtitle", "Date", "CoopTitle", "CoopDescription", "PatrolFormat"}
ENUM_FIELDS = {"Part", "VoiceLinePortrait"}
SPEAKERS = ("GermanAnnouncer", "SovietMosin")


def require(ok, message):
    if not ok:
        raise ValueError(message)


def ue(value, key=""):
    if isinstance(value, dict):
        return "(" + ",".join(f"{k}={ue(v, k)}" for k, v in value.items()) + ")"
    if isinstance(value, list):
        return "(" + ",".join(ue(item, key) for item in value) + ")"
    if isinstance(value, str) and key in ENUM_FIELDS:
        return value
    if isinstance(value, str):
        quoted = json.dumps(value, ensure_ascii=False)
        return f"INVTEXT({quoted})" if key in TEXT_FIELDS else quoted
    return "None" if value is None else str(value)


def properties(data):
    return {key: ue(value, key) for key, value in data.items()}


def stage_properties(stage):
    centre = dict(zip("XY", stage["centre"]))
    return properties(dict(CoopId=stage["id"], CoopTitle=stage["title"],
                           CoopDescription=stage["description"], bCoopHidden=stage["hidden"],
                           Centre=centre, RadiusCm=stage["radius"], CompletionMs=stage["completionMs"],
                           **stage.get("extra", {})))


def cue_properties(entries):
    pairs = [f"({row['id']},{ue(row['definition'])})" for row in entries]
    return {"Entries": "(" + ",".join(pairs) + ")"}


def finite(values):
    return all(type(x) in (float, int) and math.isfinite(x) for x in values)


def vector(point, axes="XYZ"):
    require(set(point) == set(axes) and finite(point.values()), f"invalid vector {point}")
    return tuple(point[key] for key in axes)


def validate_stages(data, instances=None):
    rows = data["stages"]
    require(len(rows) == len(STAGES), "stage count")
    observed = rows if instances is None else instances
    require(len(observed) == len(rows), "instance count")
    for number, suffix in enumerate(STAGES, 1):
        row = next((item for item in rows if item["id"] == number), None)
        require(row and row["suffix"] == suffix, f"missing stage {number}")
        actual = next((item for item in observed if item["id"] == number), None)
        require(actual and actual["managerOwned"] is True, f"{suffix} outer")
        require(actual["parent"] == PARENTS.get(number, "CoopMissionStage"), f"{suffix} parent")
        require(actual["package"] == ROOT + "Stages/Mission_CoopBerlin_" + suffix, f"{suffix} package")
        require(type(row["completionMs"]) is int and 0 <= row["completionMs"] < 2**31, suffix)
        require(type(row["hidden"]) is bool and (row["hidden"] or row["title"]), f"{suffix} title")
        if number in (6, 7) or number >= 10 and number != 12:
            require(len(row["centre"]) == 2 and finite(row["centre"]), f"{suffix} centre")
            require(finite([row["radius"]]) and row["radius"] > 0, f"{suffix} radius")
        require(row["properties"] == stage_properties(row), f"{suffix} import text")
    require(data["properties"] == properties(data["manager"]), "manager import text")


def asset(path, loaded):
    require(path and path.startswith(("/Game/", "/Script/")) and "." in path, f"missing asset {path}")
    require(loaded is None or path in loaded, f"unresolved asset {path}")


def validate_cues(data, loaded=None):
    rows = data["entries"]
    require(len(rows) == len(CUES), "cue count")
    for number, name in enumerate(CUES, 1):
        row = next((item for item in rows if item["id"] == number), None)
        require(row and row["name"] == name, f"missing cue {name}")
        audio = row["definition"]["Audio"]
        if audio is not None:
            asset(audio, loaded)
    require(data["properties"] == cue_properties(rows), "cue import text")


def number(value, low, high, message):
    require(finite([value]) and low <= value <= high, message)


def validate_line(shot, loaded):
    asset(shot.get("VoiceLine"), loaded)
    require(shot["VoiceLinePortrait"] in SPEAKERS, "speaker")
    number(shot["VoiceLineDelaySeconds"], 0, 10, "line delay")


def validate_tour_shot(duration, shot, loaded):
    vector(shot["FocusStart"])
    vector(shot["FocusEnd"])
    require(abs(shot["Seconds"] * 1000 - duration) <= 1, "shot seconds")
    number(shot["BlendInSeconds"], 0, shot["Seconds"], "blend")
    number(shot["RevealRadius"], 0, 20000, "reveal radius")
    for key in ("YawStart", "YawEnd"):
        number(shot[key], -360, 360, key)
    for key in ("PitchStart", "PitchEnd"):
        number(shot[key], -40, 30, key)
    for key in ("ArmLengthStart", "ArmLengthEnd"):
        number(shot[key], 0, 20000, key)
    if shot.get("VoiceLine"):
        validate_line(shot, loaded)


def validate_cut(cut, loaded, parts):
    """Same rules as FCoopFilmCut::Ready, so a bad file fails here instead of in the lobby gate."""
    shots = cut["Shots"]
    require(1 <= len(shots) <= 32, "shot count")
    require(sum(s["DurationMs"] for s in shots) <= 300000, "cut duration")
    for index, row in enumerate(shots):
        duration, part = row["DurationMs"], row["Part"]
        require(type(duration) is int and duration > 0, "shot duration")
        require(part in parts, f"part {part}")
        before = shots[index - 1]["Part"] if index else None
        after = shots[index + 1]["Part"] if index + 1 < len(shots) else None
        if part == "Tour":
            require(after in ("Tour", "Return"), "tour runs on or returns")
            validate_tour_shot(duration, row["Shot"], loaded)
        elif part == "Return":
            require(before == "Tour", "return without tour")
            require(abs(cut["Settings"]["ReturnSeconds"] * 1000 - duration) <= 1, "return seconds")
        elif part == "Live":
            validate_line(row["Shot"], loaded)
        elif part == "Intro":
            vector(cut["Intro"]["CameraOffset"])
    require(sum(s["Part"] == "Return" for s in shots) <= 1, "one tour per cut")


def validate_films(data, loaded=None):
    source = data["source"]
    for key in CUTS:
        validate_cut(source[key], loaded, PARTS[key])
    shot = source["Sturmovik"]["Shots"]
    require(len(shot) == 1 and shot[0]["DurationMs"] == 9000, "takeoff duration/count")
    camera = source["Camera"]
    for path in (source["Hold"], source["Overlay"], camera["Sequence"]):
        asset(path, loaded)
    vector(camera["BackdropLocation"])
    start = vector(source["Runway"]["RollStart"])
    end = vector(source["Runway"]["LiftOff"])
    length = math.dist(start[:2], end[:2])
    require(length > 1e-8, "degenerate runway")
    points = [vector(p) for p in source["Trajectory"]]
    require(len(points) == 91, "Berlin needs 91 samples")
    remaining = sum((end[i]-points[0][i])*(end[i]-start[i])/length for i in range(2))
    require(abs(remaining-6000) <= 100, "crossing")
    require(data["properties"] == properties(source), "film import text")


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def check(directory=HERE, loaded=None, instances=None):
    stages, cues, films = [read(directory / (name + ".json")) for name in ("stages", "cues", "films")]
    for data in (stages, cues, films):
        require(not any(part in json.dumps(data).lower() for part in ("/gercampaign/", "/germissions/")),
                "solo dependency")
    validate_stages(stages, instances)
    validate_cues(cues, loaded)
    validate_films(films, loaded)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--loaded", type=Path)
    parser.add_argument("--instances", type=Path)
    args = parser.parse_args()
    check(loaded=set(read(args.loaded)) if args.loaded else None,
          instances=read(args.instances) if args.instances else None)
    print("Story data OK", "with resolved paths" if args.loaded else "(soft loads unchecked)",
          "with placed stage metadata" if args.instances else "(placed instances unchecked)")
