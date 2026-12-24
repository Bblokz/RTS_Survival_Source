"""Do units stand out? Tanks of both sides on steppe, ash, chalk and burnt field, then the game camera. In memory: remove() afterwards, never save between."""
import unreal
import ku_map_build as G
import ku_capture as cap

TANKS = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
KING = TANKS + "Ger_Heavy/TigerII/Ger_Vehicle_TigerII"
SPOTS = (("dead_company", -1800.0, -12300.0), ("ford_allies", -21293.0, 428.0), ("burnt_field", -7400.0, 18600.0), ("trench_west", -3100.0, -16100.0))
_made = []


def place(other):
    for _name, x, y in SPOTS:
        for bp, dx, dy, yaw in ((KING, 500.0, -900.0, 35.0), (other, -500.0, 1000.0, 250.0), (other, 900.0, 1500.0, 210.0)):
            px, py = x + dx, y + dy
            a = G.sub().spawn_actor_from_object(unreal.load_asset(bp), unreal.Vector(px, py, G.gz(px, py) + 60.0), unreal.Rotator(0.0, 0.0, yaw))
            if a:
                a.set_actor_label("TMP_UnitView")
                _made.append(a)
    print("units", len(_made))


def remove():
    n = 0
    for a in G.W.all_actors():
        if a.get_actor_label().startswith("TMP_UnitView"):
            G.sub().destroy_actor(a)
            n += 1
    print("removed", n)
