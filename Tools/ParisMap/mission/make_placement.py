"""Writes Saved/Paris/mission/placement.json: the crowns and the tagged points that the match reads (CoopParisTypes.h).

    python make_placement.py

Positions come from MapDesigner/ParisCoop/paris_A.layout.json, so a changed layout only needs another run.
"""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
LAYOUT = ROOT / "MapDesigner/ParisCoop/paris_A.layout.json"
OUT = ROOT / "Saved/Paris/mission/placement.json"
CROWN = "/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Paris/BP_CoopParis_Crown.BP_CoopParis_Crown_C"
MANAGER = "/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Paris/BP_CoopParisMissionManager.BP_CoopParisMissionManager_C"
POINT = "/Script/Engine.TargetPoint"
PREFIX = "PAR_MISSION_"
NAMES = {"tower": "Tower", "arc": "Arc", "invalides": "Invalides"}
# Both players look and drive west into the city, the Soviets east.
WEST, EAST = -90.0, 90.0
MARKER_HEIGHT = 50.0
# The road behind the Harvest base, still inside the play area.
RETREAT = (8000.0, -33800.0)
# On the bridge deck the landscape below is the river bed, so these points carry their own height.
DECK_HEIGHT = 150.0


def on_deck(point, deck):
    """Whether a point of an artery lies between the banks on the wreck."""
    return any(abs(point[0] - x) < 1 and abs(point[1] - y) < 1 for x, y in deck[1:-1])


def build():
    layout = json.loads(LAYOUT.read_text(encoding="utf-8"))
    spots = {row["id"]: row for row in layout["features"]}
    deck = spots["wreck_deck"]["spine"]
    actors = []

    def add(label, tag, at, yaw=0.0, kind=POINT, ground=True, height=MARKER_HEIGHT):
        height = 0.0 if kind == CROWN else height
        actors.append({"label": PREFIX + label, "class": kind, "at": [at[0], at[1], height], "yaw": yaw, "scale": 1,
                       "ground": ground, "props": {"tags": [tag]} if tag else {}})

    add("Manager", None, spots["hq_1"]["at"], kind=MANAGER)
    for number in (1, 2):
        add("Start_%d" % number, "Coop.Start.%d" % number, spots["hq_%d" % number]["at"], WEST)
    add("SovietHQ", "Coop.Paris.SovietHQ", spots["hq_soviet"]["at"], EAST)
    add("Retreat", "Coop.Paris.Retreat", RETREAT, WEST)
    add("Bridge_Light", "Coop.Paris.Bridge.Light", spots["concorde"]["at"], ground=False, height=DECK_HEIGHT)
    for number, bridge in enumerate(("wreck_deck", "bir_hakeim"), 1):
        add("Bridge_Heavy_%d" % number, "Coop.Paris.Bridge.Heavy.%d" % number, spots[bridge]["at"], ground=False,
            height=DECK_HEIGHT)
    add("Heart", "Coop.Paris.Heart", spots["heart"]["at"])
    for key, name in NAMES.items():
        add("Crown_" + name, "Coop.Paris.Crown." + name, spots["crown_" + key]["at"], kind=CROWN)
        add("Nest_" + name, "Coop.Paris.Nest." + name, spots["nest_" + key]["at"])
        artery = spots["artery_" + key]
        weak = artery["at"]
        # The Arc's weak spot lies on the wreck, over the river.
        over_river = key == "arc"
        add("Artery_" + name, "Coop.Paris.Artery." + name, weak, ground=not over_river,
            height=DECK_HEIGHT if over_river else MARKER_HEIGHT)
        # The first point is the nest and the last one the heart: the code adds both itself.
        for number, point in enumerate(artery["spine"][1:-1], 1):
            high = on_deck(point, deck)
            add("ArteryPoint_%s_%d" % (name, number), "Coop.Paris.ArteryPoint.%s.%d" % (name, number), point,
                ground=not high, height=DECK_HEIGHT if high else MARKER_HEIGHT)
    return {"package": "Mission", "prefix": PREFIX, "actors": actors}


if __name__ == "__main__":
    data = build()
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(json.dumps(data, indent=1) + "\n", encoding="utf-8")
    print("placed", len(data["actors"]), "actors in", OUT)
