"""Run with python -m unittest discover -s Tools/Multiplayer/coop/berlin/play."""
import contextlib
import io
import unittest
from unittest.mock import patch

import compare_berlin as berlin


def log(side, case, soldier=None):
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
        if soldier and step in soldier:
            rows.append(f"RTS_NET_SMOKE BERLIN_UNIT step={step} key=9 owner=3 kind=s "
                        f"hp={soldier[step]} x=0 y=0 z=0")
            count += 1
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

    def supply(self, recaptured_by):
        """Four trucks; player 2 captures the point first, and it changes hands once before the last truck."""
        def with_point(role):
            text = log(role, "Supply")
            for index in range(1, 5):
                generation, holder = (5, recaptured_by) if index == 4 else (3, 2)
                line = next(l for l in text.splitlines() if f"check=truck{index} " in l)
                owner = line.replace("owner=1 trip=4", f"owner={recaptured_by} trip=4")
                text = text.replace(line, f"RTS_NET_SMOKE BERLIN_SUPPLY owner=2 holder={holder} "
                                          f"generation={generation} phase=1\n{owner}")
            return text
        with contextlib.redirect_stdout(io.StringIO()):
            berlin.compare(with_point("host").splitlines(), with_point("guest").splitlines(), "Supply", "abc")

    def test_recapture_restarts_the_turns(self):
        self.supply(1)
        self.supply(2)

    def test_truck_turns(self):
        with self.assertRaises(ValueError):
            self.compare("Supply", "owner=1 trip=4", "owner=2 trip=4", side="host")

    def test_hidden_crew_may_be_missing(self):
        row = ("RTS_NET_SMOKE BERLIN_UNIT step=build1 key=77 owner=3 kind=s hp=160 x=0 y=0 z=0{}\n"
               "RTS_NET_SMOKE BERLIN_STATE step=build1 ")
        state = "RTS_NET_SMOKE BERLIN_STATE step=build1 "
        for extra, passes in ((" hidden=1", True), ("", False)):
            host = log("host", "Opening")
            line = next(l for l in host.splitlines() if state in l)
            count = int(line.split("units=")[1].split()[0])
            host = host.replace(line, line.replace(f"units={count}", f"units={count+1}")).replace(state, row.format(extra))
            with self.subTest(extra=extra), contextlib.redirect_stdout(io.StringIO()):
                if passes:
                    berlin.compare(host.splitlines(), log("guest", "Opening").splitlines(), "Opening", "abc")
                else:
                    with self.assertRaises(ValueError):
                        berlin.compare(host.splitlines(), log("guest", "Opening").splitlines(), "Opening", "abc")

    def test_unit_spawned_between_the_samples_must_reach_the_host_next_step(self):
        for count, host_next, passes in ((2, ("5", "6"), True), (3, ("5", "6", "7"), False), (1, (), False)):
            extra = {str(5 + index): {} for index in range(count)}
            state = berlin.Convergence("quiet")
            with self.subTest(count=count, host_next=host_next):
                left = state.guest_only("build1", {}, extra)
                self.assertEqual(bool(left), count > berlin.IN_FLIGHT)
                if passes:
                    self.assertFalse(state.guest_only("build2", dict.fromkeys(host_next, {}), extra))
                elif not left:
                    with self.assertRaises(ValueError):
                        state.guest_only("build2", {}, extra)
        self.assertTrue(berlin.Convergence("quiet").guest_only("quiet", {}, {"5": {}}))

    def test_bounds(self):
        self.compare(old="hp=100 x=0", new="hp=99 x=50")
        self.compare(old="kind=s hp=100 x=0", new="kind=s hp=101 x=60")

    def test_rejects_bad_evidence(self):
        for old, new in (("PASS", "FAIL"), ("run=abc", "run=other"), ("127.0.0.1", "192.0.2.1"), ("at=3700", "at=4200"),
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

    def test_ensures_count_only_outside_the_main_menu(self):
        ensure = "[0]LogOutputDevice: Error: Ensure condition failed: false  [File:Matrix.h] [Line: 429]\n"
        menu = "[0]LogLoad: LoadMap: /Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame\n"
        match = "[0]LogLoad: LoadMap: 127.0.0.1/Game/RTS_Survival/Maps/COOP/Coop_Berlin?RTSReturn\n"
        logs = {role: log(role, "Return") for role in ("host", "guest")}
        with contextlib.redirect_stdout(io.StringIO()):
            berlin.compare(logs["host"].splitlines(), (menu + ensure + match + logs["guest"]).splitlines(), "Return", "abc")
        math = "[0]LogUnrealMath: Error: TMatrix<T>::InverseFast(), trying to invert a NIL matrix\n"
        for extra in (ensure, math, menu + "[0]Fatal error: boom\n" + match):
            with self.subTest(extra=extra), self.assertRaises(ValueError), contextlib.redirect_stdout(io.StringIO()):
                berlin.compare(logs["host"].splitlines(), (extra + logs["guest"]).splitlines(), "Return", "abc")

    def test_guest_one_revision_off_only_at_a_host_revision(self):
        old = "step=vote1 t=3 units="
        logs = {role: log(role, "Opening") for role in ("host", "guest")}
        line = next(row for row in logs["guest"].splitlines() if old in row)
        moved = line.replace("revision=3 digest=23 rows=19", "revision=4 digest=77 rows=20")
        guest = logs["guest"].replace(line, moved).splitlines()
        committed = "RTS_NET_SMOKE BERLIN_REVISION revision=4 digest=77 rows=20"
        with contextlib.redirect_stdout(io.StringIO()):
            berlin.compare((logs["host"] + "\n" + committed).splitlines(), guest, "Opening", "abc")
        for host in (logs["host"], logs["host"] + "\n" + committed.replace("digest=77", "digest=78")):
            with self.subTest(host=host[-40:]), self.assertRaises(ValueError), contextlib.redirect_stdout(io.StringIO()):
                berlin.compare(host.splitlines(), guest, "Opening", "abc")

    def test_guest_two_revisions_ahead_passes_three_fails(self):
        for ahead, passes in ((2, True), (3, False)):
            left = dict(revision="3", digest="1", rows="20")
            right = dict(revision=str(3 + ahead), digest="77", rows="20")
            with self.subTest(ahead=ahead):
                if passes:
                    berlin.mission(left, right, {3 + ahead: (77, 20)}, False)
                    with self.assertRaises(ValueError):
                        berlin.mission(left, right, {3 + ahead: (78, 20)}, False)
                else:
                    with self.assertRaises(ValueError):
                        berlin.mission(left, right, {3 + ahead: (77, 20)}, False)

    def test_hit_between_the_samples_needs_the_hosts_later_health(self):
        later = berlin.later_health(["x RTS_NET_SMOKE BERLIN_HEALTH step=waves key=1736 hp=974.000"])
        state = berlin.Convergence("waves")
        with self.assertRaises(ValueError):
            state.check_health("waves", "1736", "v", 994.433, 974.0)
        state.later = later
        state.check_health("waves", "1736", "v", 994.433, 974.0)
        for step, key, copy in (("waves", "1736", 960.0), ("war", "1736", 974.0), ("waves", "9", 974.0)):
            with self.subTest(step=step, key=key, copy=copy), self.assertRaises(ValueError):
                state.check_health(step, key, "v", 994.433, copy)

    def test_guest_may_show_the_hosts_previous_health_once(self):
        state = berlin.Convergence("relay")
        state.recent_hp = {516: 720.0}
        state.check_health("skip", 516, "v", 920.0, 720.0)
        with self.assertRaises(ValueError):
            state.check_health("arrival", 516, "v", 920.0, 720.0)
        state.check_health("arrival", 516, "v", 920.0, 920.0)
        state.check_health("orders", 516, "v", 920.0, 720.0)

    def test_only_a_brand_new_soldier_may_show_the_default_health_in_play(self):
        for step, fresh, copy in (("waves", False, 100.0), ("waves", True, 90.0), ("relay", True, 100.0)):
            with self.subTest(step=step, fresh=fresh, copy=copy), self.assertRaises(ValueError):
                berlin.Convergence("relay").check_health(step, 6273, "s", 160.0, copy, fresh)
        state = berlin.Convergence("relay")
        state.check_health("waves", 6273, "s", 160.0, 100.0, True)
        with self.assertRaises(ValueError):
            state.check_health("supply", 6273, "s", 160.0, 100.0, True)

    def test_health_the_host_never_had_fails(self):
        state = berlin.Convergence("relay")
        with self.assertRaises(ValueError):
            state.check_health("skip", 516, "v", 920.0, 720.0)
        state.recent_hp = {516: 720.0}
        with self.assertRaises(ValueError):
            state.check_health("skip", 516, "v", 920.0, 700.0)
        with self.assertRaises(ValueError):
            state.check_health("relay", 516, "v", 920.0, 720.0)

    def test_only_a_sample_from_just_before_counts_as_recent(self):
        units = {"skip": {516: {"hp": "720.000"}}}
        near = {"skip": {"t": "10.0"}, "arrival": {"t": "11.8"}}
        far = {"skip": {"t": "10.0"}, "arrival": {"t": "13.0"}}
        self.assertEqual(berlin.recent_health(near, units, "skip", "arrival"), {516: 720.0})
        self.assertEqual(berlin.recent_health(far, units, "skip", "arrival"), {})
        self.assertEqual(berlin.recent_health(near, units, None, "skip"), {})

    def test_stepped_soldiers_get_a_step_of_room(self):
        old = "step=orders key=2 owner=2 kind=s hp=100 x=0 y=0 z=0"
        for new, passes in ((old.replace("x=0", "x=200") + " tick=0.50 remote=0", True),
                            (old.replace("x=0", "x=2000") + " tick=0.50 remote=0", False),
                            (old.replace("x=0", "x=200") + " tick=0.50 remote=1", False),
                            (old.replace("x=0", "x=200"), False)):
            with self.subTest(new=new):
                if passes:
                    self.compare("Opening", old, new, "host")
                    continue
                with self.assertRaises(ValueError):
                    self.compare("Opening", old, new, "host")

    def compare_soldier(self, host, guest):
        with contextlib.redirect_stdout(io.StringIO()):
            berlin.compare(log("host", "Opening", host).splitlines(),
                           log("guest", "Opening", guest).splitlines(), "Opening", "abc")

    def test_new_soldier_health_may_arrive_only_while_filling(self):
        self.compare_soldier({"vote1": 160, "vote2": 160}, {"vote1": 100, "vote2": 160})
        with self.assertRaises(ValueError):
            self.compare_soldier({"harvest": 160}, {"harvest": 100})

    def test_default_health_requires_new_soldier_and_convergence_even_after_a_gap(self):
        for guest in ({"opening": 15, "vote1": 100}, {"vote1": 100, "vote2": 100},
                      {"vote1": 100, "skip": 100}):
            host = {step: 15 for step in guest}
            if "skip" in guest:
                host["vote2"] = 15
            with self.subTest(guest=guest), self.assertRaises(ValueError):
                self.compare_soldier(host, guest)

    def test_fresh_unit_must_arrive_by_next_sample_or_leave_host(self):
        fresh = "100 fresh=1"
        self.compare_soldier({"opening": fresh, "vote1": 100}, {"vote1": 100})
        # During the opening steps late soldiers are expected; from the play steps on they must arrive.
        for host in ({"build1": fresh, "build2": 100}, {"harvest": fresh, "patrol": fresh},
                     {"quiet": fresh}):
            with self.subTest(host=host), self.assertRaises(ValueError):
                self.compare_soldier(host, {})

    def test_committed_revision_lag_rejected_at_final_and_return(self):
        for case in ("Opening", "Return"):
            revision = len(berlin.BASE + berlin.CASES[case])
            host = log("host", case) + f"\nRTS_NET_SMOKE BERLIN_REVISION revision={revision-1} digest=23 rows=19"
            guest = log("guest", case).replace(f"revision={revision} ", f"revision={revision-1} ")
            with self.subTest(case=case), self.assertRaises(ValueError), contextlib.redirect_stdout(io.StringIO()):
                berlin.compare(host.splitlines(), guest.splitlines(), case, "abc")

    def test_guest_ahead_at_a_strict_sample_needs_the_hosts_own_commit(self):
        left = dict(revision="368", digest="1", rows="20", objectives="5", plates="16", patrol="23")
        right = dict(left, revision="369", digest="77")
        berlin.mission(left, right, {369: (77, 20)}, True)
        rejected = {"other state": (right, {369: (78, 20)}), "unknown commit": (right, {}),
                    "too far ahead": (dict(right, revision="371"), {371: (77, 20)}),
                    "behind": (dict(right, revision="367"), {367: (77, 20)}),
                    "objectives": (dict(right, objectives="6"), {369: (77, 20)})}
        for name, (guest, committed) in rejected.items():
            with self.subTest(name=name), self.assertRaises(ValueError):
                berlin.mission(left, guest, committed, True)

    @patch.dict(berlin.CASES, Return=["return", "relay"])
    def test_return_requires_full_agreement_even_before_another_step(self):
        self.compare("Return")
        revision = len(berlin.BASE) + 1
        host = log("host", "Return") + f"\nRTS_NET_SMOKE BERLIN_REVISION revision={revision-1} digest=23 rows=19"
        guest = log("guest", "Return")
        state = next(row for row in guest.splitlines() if "BERLIN_STATE step=return " in row)
        for field in ("revision", "digest", "objectives", "plates", "patrol"):
            value = int(state.split(field + "=")[1].split()[0])
            changed = state.replace(f"{field}={value}", f"{field}={value-1}")
            with self.subTest(field=field), self.assertRaises(ValueError), contextlib.redirect_stdout(io.StringIO()):
                berlin.compare(host.splitlines(), guest.replace(state, changed).splitlines(), "Return", "abc")

    def test_host_velocity_moves_the_host_row_to_the_guest_sample_time(self):
        row = "step=orders key=1 owner=1 kind=v hp=100 x=0 y=0 z=0"
        index = (berlin.BASE + berlin.CASES["Opening"]).index("orders") + 1
        for velocity, passes in ((" vx=1000 vy=0 vz=0", True), ("", False)):
            logs = {role: log(role, "Opening") for role in ("host", "guest")}
            logs["host"] = logs["host"].replace(row, row + velocity, 1)
            logs["guest"] = logs["guest"].replace(row, row.replace("x=0", "x=100"), 1)
            logs["guest"] = logs["guest"].replace(f"step=orders t={index} ", f"step=orders t={index}.1 ", 1)
            with self.subTest(velocity=velocity), contextlib.redirect_stdout(io.StringIO()):
                if passes:
                    berlin.compare(logs["host"].splitlines(), logs["guest"].splitlines(), "Opening", "abc")
                    continue
                with self.assertRaises(ValueError):
                    berlin.compare(logs["host"].splitlines(), logs["guest"].splitlines(), "Opening", "abc")

    def test_only_fresh_host_units_may_be_missing_on_the_guest(self):
        state = "BERLIN_STATE step=harvest t="
        new = "RTS_NET_SMOKE BERLIN_UNIT step=harvest key=9 owner=3 kind=s hp=100 x=0 y=0 z=0"
        for fresh, passes in ((" fresh=1", True), ("", False)):
            logs = {role: log(role, "Opening") for role in ("host", "guest")}
            index = logs["host"].index(state)
            line = logs["host"].rindex("\n", 0, index) + 1
            host_state = logs["host"][line:logs["host"].index("\n", index)]
            logs["host"] = logs["host"].replace(host_state, new + fresh + "\n" + host_state.replace("units=3", "units=4"), 1)
            with self.subTest(fresh=fresh), contextlib.redirect_stdout(io.StringIO()):
                if passes:
                    berlin.compare(logs["host"].splitlines(), logs["guest"].splitlines(), "Opening", "abc")
                    continue
                with self.assertRaises(ValueError):
                    berlin.compare(logs["host"].splitlines(), logs["guest"].splitlines(), "Opening", "abc")

    def test_rejects_host_errors(self):
        for case, old, new in (("Loss", "check=loss", "check=other"), ("Win", "count=20", "count=0"),
                               ("Alarm", "survivors=6", "survivors=7"), ("Opening", "trained=3", "trained=0"),
                               ("Opening", "600,200,100", "600,0,100"), ("Grants", "jager=1", "jager=2")):
            with self.subTest(case=case), self.assertRaises(ValueError):
                self.compare(case, old, new, "host")


if __name__ == "__main__":
    unittest.main()
