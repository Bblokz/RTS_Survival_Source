"""fight_table.py <probe log>   one line per sample of the fight: seconds since the first Attack, seconds since the last salvo was fired, units, gpu median and p90, game and render ms."""
import re, sys
sec = lambda l: (lambda m: int(m[1]) * 3600 + int(m[2]) * 60 + int(m[3]) + int(m[4]) / 1000.0)(re.match(r"\[[\d.]+-(\d+)\.(\d+)\.(\d+):(\d+)\]", l))
attack = salvo = None
units = ""
print("s after attack, s after salvo fired, gpu median, gpu p90, game, render, units (germans/soviets)")
for l in open(sys.argv[1], encoding="utf-8", errors="ignore"):
    if "script [Attack]" in l and attack is None:
        attack = sec(l)
    elif "::SalvoFired" in l:
        salvo = sec(l)
    m = re.search(r"script \[Units\] player1=(\d+) player2=(\d+)", l)
    if m:
        units = "%s/%s" % m.groups()
    m = re.search(r"step view=.*gpu_median=([\d.]+) gpu_p90=([\d.]+) game=([\d.]+) render=([\d.]+)", l)
    if m:
        print("%6s %6s  %s %s %s %s  %s" % ("-" if attack is None else "%.0f" % (sec(l) - attack), "-" if salvo is None else "%.0f" % (sec(l) - salvo), *m.groups(), units))
