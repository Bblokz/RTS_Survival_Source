"""Writes the pictures of the saved files from a fresh load in the chosen light: only what the game's own code puts on, nothing swapped. The one coated tank is dressed by hand with the live coat."""
import make_views_dusk as D
R, PY = D.R, D.PY
L = D.L[:]
L = [a for a in L if a.split()[0] in ("1", "2", "40")]
t = 60.0


def do(line, wait=0.0):
    global t
    L.append("%.2f %s" % (t, line)); t += wait


do("view " + D.V[0][1], .2); do(PY + "light.py dusk", 6); do(PY + "coat.py liveshare 0.9 290 0 -5800 -200", .3)
for n, (name, pose) in enumerate(D.V + (("tank15", "-5800 -200 100 1500 -48 -90 90"),)):
    do("view " + pose, .2)
    for _ in range(8 if n == 0 else 3):
        do(PY + "rest.py 2", .1)
    t += 1.6; do("shot " + name, .3)
do(PY + "wears.py", .2); do(PY + "coat.py count", .2); do("quit")
open(R + "views_fresh_dusk.txt", "w", newline="\n").write("\n".join(L) + "\n"); print("fresh %.0f s, %d pictures" % (t, sum(" shot " in a for a in L)))
