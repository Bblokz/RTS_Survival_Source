"""Capture lists for run_captures.sh: before.txt (no colour, a sample), blue.txt (all vehicles), rest.txt (the sample in blue,
some in other colours, veterans, two factories)."""
import re
W = "D:/UE5Projects/RTS_Survival/Saved/SovietVehicleTeamColor/"
V = [l.strip() for l in open(W + "vehicles.txt") if l.strip() and "HQ_Truck" not in l]
N = lambda c: re.sub(r"^Rus_(Vehicle|ArmoredCar|Harvester)_|_C$", "", c.split(".")[-1])
C = dict(blue="0.02,0.1,0.85,1", red="0.7,0.02,0.02,1", white="0.85,0.85,0.85,1", yellow="0.85,0.6,0.02,1", green="0.05,0.5,0.05,1")
SAMPLE = r"^(T3485_Soviet|T3485|T3476_Soviet|IS-2_Soviet|IS-3_Soviet|KV-1_L11_Soviet|KV-1E|KV-2_Kletka_Soviet|SU76_Soviet|Su85_Soviet|ISU152|T-28|T-35|BT-7_Soviet|T26|T26_Soviet|T-70_Soviet|T50_Soviet|T44_100L|SMK|KV3|BA11_Soviet|ZilTroops|ZilFuel|BM13_Forge|GAZMM72K|ZIS5V|SovietTanker_Forge|IS6|MS1_Soviet)$"
S = [v for v in V if re.search(SAMPLE, N(v))]
line = lambda tag, v, o="": "%s_%s=%s%s\n" % (tag, N(v), v, "|" + o if o else "")
warm = [line("Warmup%d" % i, v) for i, v in enumerate(S[:3])]
open(W + "before.txt", "w").writelines(warm + [line("Default", v) for v in S])
open(W + "blue.txt", "w").writelines(warm + [line("Blue", v, "TeamColor=" + C["blue"]) for v in V])
pick = lambda rx: [v for v in S if re.search(rx, N(v))]
R = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/"
open(W + "rest.txt", "w").writelines(warm + [line("Blue", v, "TeamColor=" + C["blue"]) for v in S] +
    [line("Red", v, "TeamColor=" + C["red"]) for v in pick("^(T3485_Soviet|IS-2_Soviet|BA11_Soviet|KV-2_Kletka_Soviet|ZilTroops)$")] +
    [line(k.title(), v, "TeamColor=" + C[k]) for v in pick("^(T3476_Soviet|KV-1E)$") for k in ("white", "yellow", "green")] +
    [line("VetBlue", v, "TeamColor=%s|Veterancy=2" % C["blue"]) for v in pick("^(T3485_Soviet|IS-2_Soviet|KV-1_L11_Soviet|BT-7_Soviet|ZilTroops)$")] +
    [line("BlueBuilding", R + b + "." + b + "_C", "TeamColor=" + C["blue"]) for b in ("Rus_Building_Factory", "Rus_Building_PlatformFactory")])
print(len(V), len(S), sum(1 for _ in open(W + "rest.txt")))
