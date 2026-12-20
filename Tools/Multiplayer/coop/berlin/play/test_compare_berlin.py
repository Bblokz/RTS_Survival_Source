"""Run with python -m unittest discover -s Tools/Multiplayer/coop/berlin/play."""
import contextlib
import io
import unittest

import compare_berlin as berlin


def log(side, case):
    steps = berlin.BASE + berlin.CASES[case]
    rows = [] if side == "host" else ["RTS_NET_SMOKE BERLIN_JOIN route=127.0.0.1:7777"]

    def check(name, detail=""):
        rows.append(f"[frame] RTS_NET_SMOKE BERLIN check={name} side={side} run=abc case={case} {detail} result=PASS")

    check("released", "hash=" + "a"*64)
    check("opening", "start=1000 at=1020")
    check("vote1", "at=2100")
    check("vote2", "skip=3700")
    check("skip", "at=3700")
    check("arrival")
    check("submitted")
    check("own", "id=1 accepted=1 reason=0")
    check("foreign", "id=2 accepted=0 reason=3")
    for owner in "12":
        local = (side == "host") == (owner == "1")
        check("hq" + owner, f"owner={owner} local={int(local)}")
        check("build" + owner, f"owner={owner} parent={owner} slot=0 built=1 request={3 if local else 0} actor=4{owner}")
    check("patrol", "count=6")
    if side == "host":
        for owner in "12":
            check("wallet" + owner, "resources=600,200,100")
            check("force" + owner, "units=8")
            check("gather" + owner, "loaded=2")
        check("harvest")
        check("quiet", "built=2 trained=3")
    if "grants" in steps:
        check("grants", "cellar=30000 crash=30100")
        if side == "host":
            check("delivery", "burrowers=1 jager=1")
    if case == "Return":
        check("return", "generation=2")
    if "supply" in steps:
        for index, owner in enumerate("2121", 1):
            check(f"truck{index}", f"owner={owner} trip={index}")
        check("supply", "generation=1")
    if "alarm" in steps:
        check("alarm", "at=90000")
        check("siren")
        check("reichstag", "start=90500")
        check("war")
        if side == "host":
            check("handoff", "adopted=6 survivors=6")
            check("waves", "ground=12")
    if "relay" in steps:
        check("relay", "owner=2 palette=2 material=flag")
    if "loss" in steps:
        check("one_hq")
        check("loss")
    if "win" in steps:
        check("cleared", "waves=3")
        if side == "host":
            check("kills", "count=20 defeated=14")
        check("win")
    for index, step in enumerate(steps, 1):
        for owner, kind in enumerate("vsv", 1):
            rows.append(f"RTS_NET_SMOKE BERLIN_UNIT step={step} key={owner} owner={owner} kind={kind} "
                        "hp=100 x=0 y=0 z=0")
        count = 3
        if step in ("build1", "build2"):
            owner = step[-1]
            rows.append(f"RTS_NET_SMOKE BERLIN_UNIT step={step} key=4{owner} owner={owner} kind=b "
                        "hp=100 x=0 y=0 z=0")
            count += 1
        rows.append(f"RTS_NET_SMOKE BERLIN_STATE step={step} t={index} units={count} revision={index} "
                    "digest=23 rows=19 objectives=42 plates=16 patrol=6")
    check("complete")
    return "\n".join(rows)


class BerlinLogTests(unittest.TestCase):
    def compare(self, case="Full", old=None, new=None, side="guest"):
        logs = {role: log(role, case) for role in ("host", "guest")}
        if old:
            self.assertIn(old, logs[side])
            logs[side] = logs[side].replace(old, new, 1)
        with contextlib.redirect_stdout(io.StringIO()):
            berlin.compare(logs["host"].splitlines(), logs["guest"].splitlines(), case, "abc")

    def test_cases(self):
        for case in berlin.CASES:
            with self.subTest(case=case):
                self.compare(case)

    def test_bounds(self):
        self.compare(old="hp=100 x=0", new="hp=99 x=50")
        self.compare(old="kind=s hp=100 x=0", new="kind=s hp=101 x=60")

    def test_rejects_bad_evidence(self):
        for old, new in (("PASS", "FAIL"), ("run=abc", "run=other"), ("127.0.0.1", "192.0.2.1"), ("at=3700", "at=4100"),
                         ("check=vote1", "check=vote2"), ("accepted=0", "accepted=1"),
                         ("check=siren", "check=other"), ("palette=2", "palette=1"),
                         ("trip=3", "trip=2"), ("check=complete", "check=other"),
                         ("owner=1 kind=v", "owner=2 kind=v"), ("key=2", "key=1"),
                         ("digest=23", "digest=24"), ("objectives=42", "objectives=43"),
                         ("patrol=6", "patrol=0"), ("hp=100", "hp=98"), ("x=0", "x=50.1"),
                         ("x=0", "x=nan"), ("units=3", "units=4"), ("t=1 units", "t=1.5 units")):
            with self.subTest(old=old), self.assertRaises(ValueError):
                self.compare(old=old, new=new)

    def without_soldier(self, step, time):
        """Drop the only soldier of one guest snapshot."""
        unit = f"RTS_NET_SMOKE BERLIN_UNIT step={step} key=2 owner=2 kind=s hp=100 x=0 y=0 z=0\n"
        tank = f"RTS_NET_SMOKE BERLIN_UNIT step={step} key=3 owner=3 kind=v hp=100 x=0 y=0 z=0\n"
        state = f"RTS_NET_SMOKE BERLIN_STATE step={step} t={time} units="
        self.compare("Opening", unit + tank + state + "3", tank + state + "2")

    def test_soldiers_may_arrive_late_only_before_the_harvest(self):
        self.without_soldier("opening", 2)
        with self.assertRaises(ValueError):
            self.without_soldier("harvest", berlin.BASE.index("harvest") + 1)

    def test_a_soldier_without_a_number_is_skipped_only_before_the_harvest(self):
        for step in ("opening", "harvest"):
            new = f"RTS_NET_SMOKE BERLIN_UNIT step={step} key=0 owner=3 kind=s hp=100 x=0 y=0 z=0\n"
            state = f"RTS_NET_SMOKE BERLIN_STATE step={step} t={(berlin.BASE.index(step) + 1)} units="
            with self.assertRaises(ValueError) if step == "harvest" else contextlib.nullcontext():
                self.compare("Opening", state + "3", new + state + "4", side="host")

    def test_requires_both_headquarters_and_paid_platforms(self):
        for side in ("host", "guest"):
            for old, new in (("check=hq1", "check=other"), ("check=build2", "check=other"),
                             ("owner=2 local=", "owner=1 local="), ("parent=1", "parent=2"),
                             ("slot=0", "slot=1"), ("built=1", "built=0"),
                             ("request=3", "request=0"), ("request=0", "request=3"),
                             ("actor=42", "actor=41"), ("request=3", "request=1")):
                with self.subTest(side=side, old=old), self.assertRaises(ValueError):
                    self.compare("Opening", old, new, side)

    def test_rejects_host_errors(self):
        for case, old, new in (("Loss", "check=one_hq", "check=other"), ("Win", "count=20", "count=0"),
                               ("Alarm", "survivors=6", "survivors=7"), ("Opening", "trained=3", "trained=0"),
                               ("Opening", "600,200,100", "600,0,100"), ("Grants", "jager=1", "jager=2")):
            with self.subTest(case=case), self.assertRaises(ValueError):
                self.compare(case, old, new, "host")


if __name__ == "__main__":
    unittest.main()
