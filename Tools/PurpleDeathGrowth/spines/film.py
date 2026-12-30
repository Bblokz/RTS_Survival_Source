"""Writes the scripts with which every kind of spine is filmed while it attacks, by the real growth and not by posed meshes: near and low first, then as the players see it.

    python film.py                    writes scripts/film_<kind>.txt; bash film.sh <kind> plays one, takes every frame and makes the film
Place: the open sunny square of Coop_Paris west of the start, flat within 3 cm. The sun shines along yaw 108, 12 degrees high, so a camera that looks along yaw 45 has it behind its
left shoulder. (In a match the camera looks along yaw -90, almost into the sun: match_<kind>.png is one picture from there.)
Places are (right, away) in centimetres from the middle, seen by the camera. The nest is small, so that it has no spines of its own but lancets; film.sh gives it no roots.
Nobody shoots ("hold *"): gun smoke would hide the blow. A second nest that hardly grows makes the ground wide on which units count as victims.
"""
import math
import os

HERE = os.path.dirname(os.path.abspath(__file__)) + "/scripts/"
MIDDLE = (-11950, 31500)
YAW = 45
TANK = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C"
SQUAD = "/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser.Squad_Ger_Mauser_C"
FPS = 30
START = 47.0                                                                 # a nest is 20 s old before anything strikes, and the warm-up needs its time
WARM = -18.0                                                                 # an attack that nobody sees: the game loads each material when it is first drawn and shows a grey one until then
FAR = (2200, -56, 90)                                                        # the camera of a match, as near as players go in a fight: distance, pitch, field of view
# number; nest; near camera: distance, pitch, look at (right, away, up); far look at; seconds near and far, counted from START;
# gap: seconds between the cuts that are not filmed, when nothing happens. spines: second, right, away; targets: second, class, right, away, yaw from the camera's
KINDS = dict(
    lancet=dict(number=0, nest=(-500, 1150), near=(1150, -20, (0, 0, 60)), far=(0, 0), cuts=(9.4, 6.4),
                spines=[(WARM + 1, 0, 0), (4.8, 0, 0), (10.2, 0, 0)],        # the first one comes by itself as soon as men stand on the cover
                targets=[(WARM, SQUAD, 0, 0, 90), (-.5, SQUAD, 0, 0, 90), (4.4, SQUAD, 0, 0, 90), (9.3, SQUAD, 0, 0, 90)]),
    # it comes up at the back half of a hull, left or right by chance: seen from behind, both sides are in the picture and in the sun. One fresh tank at the edge
    # for every cut, as the cover creeps over parked ones. The first tank is for the warm-up only
    tusk=dict(number=1, nest=(-300, 1450), near=(1300, -20, (0, 0, 110)), far=(-1150, 200), cuts=(10.6, 10.4),
              spines=[(WARM, -1700, 2300), (.2, 0, 0), (10.8, -1200, 200)],
              targets=[(WARM - 3, TANK, -1700, 2300, 40), (-1.5, TANK, 0, 0, 20), (9.0, TANK, -1200, 200, 20)]),
    scythe=dict(number=2, nest=(-1400, 850), near=(1900, -20, (250, 0, 270)), far=(330, 0), cuts=(8.4, 8.8),
                spines=[(WARM - 4, 0, 0)],
                targets=[(WARM - 1, SQUAD, 0, 450, 180), (-.25, SQUAD, 700, 0, 180), (8.3, SQUAD, 700, 0, 180)]),
    # further north than the others: the start units of the mission stand 23 m south of the middle, and a quill reaches 35 m
    quill=dict(number=3, middle=(-11950, 33300), nest=(-1400, 850), near=(1650, -20, (430, 0, 190)), far=(500, 0), cuts=(11.4, 5.0), gap=3.8,
               spines=[(WARM - 4, 0, 0)],
               targets=[(WARM - 1, SQUAD, 0, 700, 180), (-.25, SQUAD, 1000, 0, 180), (14.0, SQUAD, 1000, 0, 180)]))

# the foot 1.5 m outside the left edge: what reaches into the picture must still be drawn
for standing, up in (("scythe", 270), ("quill", 190)):
    KINDS["edge_" + standing] = dict(KINDS[standing], near=(1900, -20, (1250, 0, up)), cuts=(4.5, 0), gap=0)


def place(right, away, middle=MIDDLE):
    c, s = math.cos(math.radians(YAW)), math.sin(math.radians(YAW))
    return middle[0] + away * c - right * s, middle[1] + away * s + right * c


def stands(k):
    return k["number"] > 1


def script(kind):
    k = KINDS[kind]
    near, far = k["cuts"]
    gap = k.get("gap", 0)

    def at(right, away):
        return place(right, away, k.get("middle", MIDDLE))

    distance, pitch, look = k["near"]
    lines = ["# Written by film.py: the %s attacks, near and then as the players see it." % kind,
             "1 start", "1 hold *", "1 danger 1", "2 exec RTS.PurpleDevour.KeepVehicles",
             "2 nest Nest_Arc %d %d 1900 700" % at(*k["nest"]), "2 nest Nest_Tower %d %d 9000 1" % (MIDDLE[0] + 9000, MIDDLE[1]),
             "3 view %d %d 100 %d %d %d %d" % (*at(*k["far"]), FAR[0], FAR[1], YAW, FAR[2]),
             "%.3f view %d %d %d %d %d %d 60" % (START - 2, *at(*look[:2]), look[2], distance, pitch, YAW),
             "%.3f view %d %d 100 %d %d %d %d" % (START + near + gap, *at(*k["far"]), FAR[0], FAR[1], YAW, FAR[2])]
    for n, (when, cls, right, away, turn) in enumerate(k["targets"]):
        lines.append("%.2f unit %s%d 1 %d %d %d %s" % (START + when, kind, n, *at(right, away), YAW + turn, cls))
        if cls == SQUAD and when >= WARM and (when > WARM or not stands(k)):  # men who may not shoot walk up to the enemy: sent back to their place again and again
            # a quill takes aim 1.35 s before it throws: in between nobody may walk
            first, every = {2: (.6, 1.5), 3: (.1, .25)}.get(k["number"], (.1, .5))
            lines += ["%.2f move %s%d %d %d" % (START + when + first + every * r, kind, n, *at(right, away)) for r in range(round((10 if gap else 9) / every))]
    if gap:                                                                  # who still lives after the near cut would draw the next attack to the foot of the spine: sent off
        lines += ["%.2f move %s1 %d %d" % (START + 9.9 + .5 * r, kind, *at(3800, -900)) for r in range(14)]
    for when, right, away in k["spines"]:
        lines.append("%.2f spine %d %d %d" % (START + when, k["number"], *at(right, away)))
    for f in range(int((near + far) * FPS)):
        lines.append("%.4f shot f%05d" % (START + (f + .5) / FPS + (gap if f >= near * FPS - .01 else 0), f))
    end = START + near + gap + far
    lines.append("%.2f view %d %d 100 %d %d -90 %d" % (end + .2, *at(*k["far"]), *FAR))
    lines.append("%.2f shot match_%s" % (end + .7, kind))
    lines += ["%.2f report %s" % (end + .8, kind), "%.2f quit" % (end + 1.5)]
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    for kind in KINDS:
        open(HERE + "film_%s.txt" % kind, "w", newline="\n").write(script(kind))
        print("film_%s.txt: %.1f + %.1f s of film" % (kind, *KINDS[kind]["cuts"]))
